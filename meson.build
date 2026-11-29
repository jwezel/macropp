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

executable(
  'macropp',
  'src/main.cpp',
  link_with: macropp_lib,
  include_directories: inc,
  dependencies: [clipp_dep, glaze_dep],
  install: true,
)

test_exe = executable(
  'test_core',
  'tests/test_core.cpp',
  link_with: macropp_lib,
  include_directories: inc,
  dependencies: [clipp_dep, glaze_dep, doctest_dep],
)

test('core', test_exe)
