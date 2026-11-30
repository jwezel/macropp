project(
  'macropp',
  'cpp',
  version: '0.15.0',
  default_options: ['cpp_std=c++23', 'warning_level=3'],
)

inc = include_directories('include')

clipp_dep = dependency('clipp', method: 'pkg-config', required: true)
glaze_dep = dependency('glaze', method: 'pkg-config', required: true)
doctest_dep = dependency('doctest', method: 'pkg-config', required: true)

sources = files(
  'src/Model.cpp',
  'src/Lexer.cpp',
  'src/Directives.cpp',
  'src/Patterns.cpp',
  'src/Pratt.cpp',
  'src/Template.cpp',
  'src/Session.cpp',
  'src/Config.cpp',
)

macropp_lib = static_library(
  'macropp_core',
  sources,
  include_directories: inc,
  dependencies: [clipp_dep, glaze_dep],
)

macropp_exe = executable(
  'macropp',
  'src/main.cpp',
  link_with: macropp_lib,
  include_directories: inc,
  dependencies: [clipp_dep, glaze_dep],
  install: true,
)

pythonpp_driver_exe = executable(
  'pythonpp_driver',
  'pythonpp/driver.cpp',
  'pythonpp/filter.cpp',
  link_with: macropp_lib,
  include_directories: [inc, include_directories('.')],
  dependencies: [clipp_dep, glaze_dep],
)

test_exe = executable(
  'test_core',
  'tests/test_core.cpp',
  link_with: macropp_lib,
  include_directories: inc,
  dependencies: [clipp_dep, glaze_dep, doctest_dep],
)

test('core', test_exe)

pythonpp_cli = find_program('pythonpp/pythonpp')
pythonpp_tests = find_program('pythonpp/run_tests.sh')
pythonpp_env = environment()
pythonpp_env.set('PYTHONPP_DRIVER', pythonpp_driver_exe.full_path())
test(
  'pythonpp',
  pythonpp_tests,
  env: pythonpp_env,
  depends: [macropp_exe, pythonpp_driver_exe],
  timeout: 300,
)
