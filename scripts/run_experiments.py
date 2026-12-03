#!/usr/bin/env python3
"""Ejecuta una matriz inteligente de restauraciones y anexa tiempos a un CSV."""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from datetime import datetime, timezone
import os
from pathlib import Path
import shutil
import subprocess
import sys
from collections.abc import Iterable


ROOT = Path(__file__).resolve().parents[1]
SUPPORTED_EXTENSIONS = {".png", ".jpg", ".jpeg", ".bmp", ".tif", ".tiff"}


@dataclass(frozen=True)
class Parameters:
    smoothing: float
    iterations: int
    epsilon: float
    convergence: bool


@dataclass(frozen=True)
class Backend:
    name: str
    threads: int = 1
    block_x: int = 16
    block_y: int = 16


@dataclass(frozen=True)
class Experiment:
    algorithm: str
    backend: Backend
    parameters: Parameters


def csv_values(text: str, converter, option: str) -> list:
    try:
        values = [
            converter(value.strip()) for value in text.split(",") if value.strip()
        ]
    except ValueError as error:
        raise argparse.ArgumentTypeError(f"{option}: lista inválida") from error
    if not values:
        raise argparse.ArgumentTypeError(f"{option}: la lista no puede estar vacía")
    return values


def discover_executable(explicit: Path | None) -> Path:
    candidates: list[Path] = []
    if explicit:
        candidates.append(explicit.expanduser())
    candidates.extend(
        (ROOT / "build" / "imgrestore", ROOT / "build-runtime" / "imgrestore")
    )
    command = shutil.which("imgrestore")
    if command:
        candidates.append(Path(command))
    if os.name == "nt":
        candidates.extend(path.with_suffix(".exe") for path in list(candidates))
    for candidate in candidates:
        if candidate.is_file():
            return candidate.resolve()
    raise RuntimeError("No se encontró imgrestore. Instálalo o usa --executable RUTA.")


def capabilities(executable: Path) -> dict[str, str]:
    result = subprocess.run(
        [str(executable), "--list-capabilities"],
        text=True,
        capture_output=True,
        check=False,
    )
    if result.returncode != 0:
        raise RuntimeError(f"No se pudieron consultar capacidades:\n{result.stderr}")
    parsed: dict[str, str] = {}
    for line in result.stdout.splitlines():
        if ":" in line:
            key, value = line.split(":", 1)
            parsed[key.strip()] = value.strip()
    return parsed


def smart_cpu_threads(logical: int) -> list[int]:
    result = [1]
    value = 2
    while value < logical:
        result.append(value)
        value *= 2
    result.append(max(1, logical))
    return sorted(set(result))


def parse_blocks(text: str, maximum: int) -> list[tuple[int, int]]:
    blocks: list[tuple[int, int]] = []
    for item in text.split(","):
        parts = item.strip().lower().split("x")
        if len(parts) != 2:
            raise ValueError(f"bloque CUDA inválido: {item}")
        x, y = int(parts[0]), int(parts[1])
        if x <= 0 or y <= 0:
            raise ValueError(f"bloque CUDA inválido: {item}")
        if maximum > 0 and x * y > maximum:
            print(f"Omitiendo bloque {x}x{y}: supera {maximum} hilos por bloque.")
            continue
        blocks.append((x, y))
    if not blocks:
        raise ValueError("ningún bloque CUDA es válido para la GPU")
    return blocks


def choose_baseline(values: list, preferred):
    return preferred if preferred in values else values[len(values) // 2]


def parameter_sweep(
    lambdas: list[float], epsilons: list[float], iterations: list[int]
) -> tuple[list[Parameters], Parameters]:
    base_lambda = choose_baseline(lambdas, 1.0)
    base_epsilon = choose_baseline(epsilons, 1e-4)
    base_iterations = choose_baseline(iterations, 40)
    values: set[Parameters] = set()

    # Lambda e iteraciones se comparan con un número fijo de pasos.
    for smoothing in lambdas:
        values.add(Parameters(smoothing, base_iterations, base_epsilon, False))
    for count in iterations:
        values.add(Parameters(base_lambda, count, base_epsilon, False))

    # Epsilon solo tiene efecto con convergencia; se usa el máximo de iteraciones.
    for epsilon in epsilons:
        values.add(Parameters(base_lambda, max(iterations), epsilon, True))

    baseline = Parameters(base_lambda, base_iterations, base_epsilon, False)
    return sorted(
        values, key=lambda p: (p.convergence, p.smoothing, p.iterations, p.epsilon)
    ), baseline


def build_experiments(
    algorithms: list[str],
    parameters: list[Parameters],
    baseline: Parameters,
    have_openmp: bool,
    have_cuda: bool,
    omp_threads: list[int],
    cuda_blocks: list[tuple[int, int]],
) -> list[Experiment]:
    experiments: set[Experiment] = set()

    # Barrido numérico con el backend paralelo más capaz disponible.
    for algorithm in algorithms:
        if algorithm == "gauss-seidel":
            best = Backend("cpu", threads=1)
        elif have_cuda:
            x, y = (16, 16) if (16, 16) in cuda_blocks else cuda_blocks[0]
            best = Backend("cuda", block_x=x, block_y=y)
        elif have_openmp:
            best = Backend("openmp", threads=max(omp_threads))
        else:
            best = Backend("cpu", threads=1)
        for numeric in parameters:
            experiments.add(Experiment(algorithm, best, numeric))

    # Escalado de CPU/OpenMP/CUDA con los parámetros base, sin multiplicarlo
    # por todo el barrido numérico.
    for algorithm in algorithms:
        experiments.add(Experiment(algorithm, Backend("cpu", threads=1), baseline))
    if have_openmp:
        for algorithm in algorithms:
            if algorithm == "gauss-seidel":
                continue
            for threads in omp_threads:
                experiments.add(
                    Experiment(algorithm, Backend("openmp", threads=threads), baseline)
                )
    if have_cuda:
        for algorithm in algorithms:
            if algorithm == "gauss-seidel":
                continue
            for x, y in cuda_blocks:
                experiments.add(
                    Experiment(
                        algorithm, Backend("cuda", block_x=x, block_y=y), baseline
                    )
                )

    return sorted(
        experiments,
        key=lambda e: (
            e.algorithm,
            e.backend.name,
            e.backend.threads,
            e.backend.block_x,
            e.backend.block_y,
            e.parameters.convergence,
            e.parameters.smoothing,
            e.parameters.iterations,
            e.parameters.epsilon,
        ),
    )


def slug_number(value: float) -> str:
    return f"{value:g}".replace("-", "m").replace(".", "p")


def experiment_name(experiment: Experiment, repeat: int) -> str:
    p, b = experiment.parameters, experiment.backend
    backend = b.name
    if backend == "openmp":
        backend += f"-t{b.threads}"
    elif backend == "cuda":
        backend += f"-b{b.block_x}x{b.block_y}"
    return (
        f"{experiment.algorithm}__{backend}__l{slug_number(p.smoothing)}"
        f"__n{p.iterations}__e{slug_number(p.epsilon)}"
        f"__conv{int(p.convergence)}__r{repeat}"
    )


def find_images(directory: Path, recursive: bool, output_root: Path) -> list[Path]:
    iterator: Iterable[Path] = (
        directory.rglob("*") if recursive else directory.iterdir()
    )
    images = [
        path
        for path in iterator
        if path.is_file()
        and path.suffix.lower() in SUPPORTED_EXTENSIONS
        and output_root not in path.parents
    ]
    return sorted(images, key=lambda path: str(path).lower())


def append_runner_log(path: Path, message: str) -> None:
    timestamp = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    with path.open("a", encoding="utf-8") as stream:
        stream.write(f"{timestamp} [RUNNER] {message}\n")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--images-dir",
        action="append",
        type=Path,
        default=[],
        help="Directorio de imágenes (puede repetirse). Si se omite, usa ./images.",
    )
    parser.add_argument(
        "--output-dir", type=Path, default=ROOT / "images" / ".imgrestore_runs"
    )
    parser.add_argument("--executable", type=Path)
    parser.add_argument("--lambdas", default="0.5,1.0,2.0")
    parser.add_argument("--epsilons", default="0.01,0.001,0.0001")
    parser.add_argument("--iterations", default="20,40,80")
    parser.add_argument("--algorithms", default="jacobi,gauss-seidel,red-black")
    parser.add_argument(
        "--omp-threads",
        default="auto",
        help="Lista como 1,2,4,8; auto usa potencias de dos y el máximo lógico.",
    )
    parser.add_argument("--cuda-blocks", default="8x8,16x16,32x8")
    parser.add_argument("--repeats", type=int, default=1)
    parser.add_argument(
        "--recursive",
        action="store_true",
        help="Busca imágenes recursivamente. Si omites --images-dir, se activa por defecto.",
    )
    parser.add_argument(
        "--no-recursive",
        action="store_true",
        help="Desactiva la búsqueda recursiva (solo aplica al caso por defecto ./images).",
    )
    parser.add_argument("--overwrite-csv", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()

    if args.repeats <= 0:
        parser.error("--repeats debe ser positivo")
    input_roots = [path.expanduser().resolve() for path in args.images_dir]
    using_default_root = not input_roots
    if using_default_root:
        input_roots = [(ROOT / "images").resolve()]
    output_root = args.output_dir.expanduser().resolve()
    for root in input_roots:
        if not root.is_dir():
            parser.error(f"no existe el directorio de imágenes: {root}")
    scan_recursive = args.recursive or (using_default_root and not args.no_recursive)

    try:
        executable = discover_executable(args.executable)
        caps = capabilities(executable)
        lambdas = csv_values(args.lambdas, float, "--lambdas")
        epsilons = csv_values(args.epsilons, float, "--epsilons")
        iterations = csv_values(args.iterations, int, "--iterations")
        algorithms = [
            item.strip() for item in args.algorithms.split(",") if item.strip()
        ]
        invalid = set(algorithms) - {"jacobi", "gauss-seidel", "red-black"}
        if invalid:
            raise ValueError(f"algoritmos inválidos: {sorted(invalid)}")
        if any(value < 0 for value in lambdas):
            raise ValueError("lambda debe ser no negativa")
        if any(value <= 0 for value in epsilons):
            raise ValueError("epsilon debe ser positiva")
        if any(value < 0 for value in iterations):
            raise ValueError("iterations debe ser no negativa")

        logical = max(1, os.cpu_count() or 1)
        if args.omp_threads == "auto":
            omp_threads = smart_cpu_threads(logical)
        else:
            omp_threads = csv_values(args.omp_threads, int, "--omp-threads")
            omp_threads = sorted(
                set(value for value in omp_threads if 0 < value <= logical)
            )
            if not omp_threads:
                raise ValueError("ningún número de hilos OpenMP es válido")

        have_openmp = caps.get("OpenMP", "no").lower() in {"sí", "si", "yes"}
        have_cuda = caps.get("CUDA", "no").lower() in {"sí", "si", "yes"}
        cuda_max = int(caps.get("CUDA max threads/block", "0"))
        cuda_blocks = (
            parse_blocks(args.cuda_blocks, cuda_max) if have_cuda else [(16, 16)]
        )
        parameters, baseline = parameter_sweep(lambdas, epsilons, iterations)
        experiments = build_experiments(
            algorithms,
            parameters,
            baseline,
            have_openmp,
            have_cuda,
            omp_threads,
            cuda_blocks,
        )
        images: list[tuple[Path, Path]] = []
        for root in input_roots:
            found = find_images(root, scan_recursive, output_root)
            if (
                not found
                and not scan_recursive
                and not args.no_recursive
                and not args.recursive
            ):
                # Si el usuario apuntó a un dataset con subcarpetas, caer en modo recursivo
                # evita confusiones sin cambiar el comportamiento del caso por defecto.
                found = find_images(root, True, output_root)
                if found:
                    print(
                        f"Nota: {root} no tiene imágenes directamente; usando búsqueda recursiva.",
                        file=sys.stderr,
                    )
            for image in found:
                images.append((root, image))
        images.sort(key=lambda item: (str(item[0]).lower(), str(item[1]).lower()))
    except (RuntimeError, ValueError, argparse.ArgumentTypeError) as error:
        print(f"Error: {error}", file=sys.stderr)
        return 2

    if not images:
        roots = ", ".join(str(root) for root in input_roots)
        print(f"No se encontraron imágenes compatibles en: {roots}", file=sys.stderr)
        return 2

    total = len(images) * len(experiments) * args.repeats
    print(f"Ejecutable: {executable}")
    print(f"Imágenes: {len(images)}")
    print(f"OpenMP utilizable: {'sí' if have_openmp else 'no'}")
    print(f"CUDA utilizable: {'sí' if have_cuda else 'no'}")
    print(f"Configuraciones: {len(experiments)}")
    print(f"Ejecuciones planeadas: {total}")

    run_id = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ") + f"-{os.getpid()}"
    run_dir = output_root / "images" / run_id
    csv_path = output_root / "timings.csv"
    log_path = output_root / "experiments.log"

    if args.dry_run:
        print(f"CSV: {csv_path}")
        print(f"Log: {log_path}")
        print(f"Imágenes de salida: {run_dir}")
        for experiment in experiments:
            print(experiment_name(experiment, 0))
        return 0

    run_dir.mkdir(parents=True, exist_ok=False)
    output_root.mkdir(parents=True, exist_ok=True)
    append_runner_log(log_path, f"Inicio {run_id}; {total} ejecuciones planeadas")

    failures = 0
    completed = 0
    first = True
    prefix_dataset = (len(input_roots) > 1) or (not using_default_root)
    for repeat in range(args.repeats):
        for experiment in experiments:
            label = experiment_name(experiment, repeat)
            for images_root, image in images:
                dataset = images_root.name
                relative = image.relative_to(images_root)
                output = (
                    run_dir
                    / (dataset if prefix_dataset else "")
                    / relative.parent
                    / f"{relative.stem}__{label}{relative.suffix}"
                )
                output.parent.mkdir(parents=True, exist_ok=True)
                p, b = experiment.parameters, experiment.backend
                command = [
                    str(executable),
                    "--input",
                    str(image),
                    "--output",
                    str(output),
                    "--algorithm",
                    experiment.algorithm,
                    "--execution",
                    b.name,
                    "--lambda",
                    str(p.smoothing),
                    "--iterations",
                    str(p.iterations),
                    "--epsilon",
                    str(p.epsilon),
                    "--threads",
                    str(b.threads),
                    "--csv",
                    str(csv_path),
                    "--log",
                    str(log_path),
                    "--run-id",
                    run_id,
                    "--experiment-id",
                    label.rsplit("__r", 1)[0],
                    "--repeat-index",
                    str(repeat),
                    "--overwrite",
                ]
                if p.convergence:
                    command.append("--stop-when-converged")
                if b.name == "cuda":
                    command.extend(
                        [
                            "--cuda-block-x",
                            str(b.block_x),
                            "--cuda-block-y",
                            str(b.block_y),
                        ]
                    )
                if first and args.overwrite_csv:
                    command.append("--overwrite-csv")
                first = False

                result = subprocess.run(
                    command, text=True, capture_output=True, check=False
                )
                completed += 1
                if result.returncode != 0:
                    failures += 1
                    append_runner_log(
                        log_path,
                        f"Fallo ({result.returncode}) {image} / {label}: "
                        f"{result.stderr.strip()}",
                    )
                if completed % 10 == 0 or completed == total:
                    print(f"Progreso: {completed}/{total}; fallos: {failures}")

    append_runner_log(
        log_path, f"Fin {run_id}; completadas={completed}; fallos={failures}"
    )
    print(f"CSV: {csv_path}")
    print(f"Log: {log_path}")
    print(f"Salidas: {run_dir}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
