project('imgrestore', 'cpp', version : '0.1.0', meson_version : '>=1.1',
  default_options : ['cpp_std=c++17', 'cuda_std=c++17', 'warning_level=2'])

cpp = meson.get_compiler('cpp')
opencv = dependency('opencv4', method : 'pkg-config', required : false)
if not opencv.found()
  opencv = dependency('opencv5', method : 'pkg-config', required : false)
endif
if not opencv.found()
  opencv = dependency('OpenCV', method : 'cmake', modules : ['opencv_core', 'opencv_imgcodecs'], required : true)
endif

omp = dependency('openmp', language : 'cpp', required : get_option('openmp'))
cuda_compiler = add_languages('cuda', native : false, required : get_option('cuda'))
have_cuda = cuda_compiler

configuration = configuration_data()
configuration.set_quoted('IMGRESTORE_VERSION', meson.project_version())
git_tool = find_program('git', required : false)
commit = ''
if git_tool.found()
  commit_cmd = run_command(git_tool, 'rev-parse', '--short', 'HEAD', check : false)
  if commit_cmd.returncode() == 0
    commit = commit_cmd.stdout().strip()
  endif
endif
configuration.set_quoted('IMGRESTORE_GIT_COMMIT', commit)
configuration.set10('IMGRESTORE_HAVE_OPENMP', omp.found())
configuration.set10('IMGRESTORE_HAVE_CUDA', have_cuda)
configure_file(output : 'build_config.hpp', configuration : configuration)

inc = include_directories('include', '.')
deps = [opencv]
if omp.found()
  deps += omp
endif
if have_cuda
  # En objetivos mixtos C++/CUDA el enlazador puede ser C++; exigir cudart.
  deps += dependency('cuda', modules : ['cudart'])
endif
sources = ['src/main.cpp', 'src/cli.cpp', 'src/image_io.cpp', 'src/logger.cpp',
  'src/csv.cpp',
  'src/algorithms/jacobi.cpp', 'src/algorithms/gauss_seidel.cpp',
  'src/algorithms/red_black.cpp', 'src/backends/cpu_backend.cpp',
  'src/backends/openmp_backend.cpp']
if have_cuda
  sources += 'src/backends/cuda_backend.cu'
else
  sources += 'src/backends/no_cuda_backend.cpp'
endif

app = executable('imgrestore', sources,
  include_directories : inc,
  dependencies : deps,
  install : true,
  install_tag : 'runtime')
summary({'OpenCV' : opencv.version(), 'OpenMP' : omp.found(), 'CUDA toolchain' : cuda_compiler,
         'CUDA backend' : have_cuda}, section : 'Capacidades')
