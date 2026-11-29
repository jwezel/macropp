from conan import ConanFile


class MacroppConan(ConanFile):
    name = "macropp"
    version = "0.15.0"
    license = "GPL-2.0-only"
    settings = "os", "compiler", "build_type", "arch"
    requires = "clipp/1.2.3", "glaze/9.1.0", "doctest/2.4.11"
    generators = "MesonToolchain", "PkgConfigDeps"
    exports_sources = "meson.build", "LICENSE", "src/*", "include/*", "tests/*"

    def layout(self):
        self.folders.source = "."
        self.folders.build = "."
        self.folders.generators = "."
