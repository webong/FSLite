from conan import ConanFile
from conan.tools.files import copy, get
import os

class fsliteConan(ConanFile):
    name = "fslite"
    version = "0.2.0"
    license = "MIT"
    homepage = "https://github.com/webong/FSLite"
    description = "Embedded file engine with a C ABI, SQLite-backed volume format"
    topics = ("embedded", "filesystem", "sqlite", "c-abi")
    settings = "os", "arch", "compiler", "build_type"
    options = {"shared": [True, False], "fPIC": [True, False]}
    default_options = {"shared": False, "fPIC": True}

    def layout(self):
        self.folders.root = "."
        self.folders.source = "src"
        self.folders.build = "build"
        self.folders.package = "package"

    def package_id(self):
        del self.info.settings.compiler

    def package(self):
        copy(self, "include/*", src=self.source_folder, dst=os.path.join(self.package_folder, "include"))
        if self.options.shared:
            copy(self, "*.dll", src=self.source_folder, dst=os.path.join(self.package_folder, "bin"))
            copy(self, "*.so*", src=self.source_folder, dst=os.path.join(self.package_folder, "lib"))
            copy(self, "*.dylib", src=self.source_folder, dst=os.path.join(self.package_folder, "lib"))
        else:
            copy(self, "*.a", src=self.source_folder, dst=os.path.join(self.package_folder, "lib"))
            copy(self, "*.lib", src=self.source_folder, dst=os.path.join(self.package_folder, "lib"))
        copy(self, "fslite", src=self.source_folder, dst=os.path.join(self.package_folder, "bin"))
        copy(self, "fslite.exe", src=self.source_folder, dst=os.path.join(self.package_folder, "bin"))

    def package_info(self):
        self.cpp_info.libs = ["fslite"]
        if self.settings.os in ["Linux", "FreeBSD"]:
            self.cpp_info.system_libs = ["pthread", "dl", "m"]
        self.cpp_info.includedirs = ["include"]
        self.cpp_info.libdirs = ["lib"]
        self.cpp_info.bindirs = ["bin"]
