from conan import ConanFile
from conan.errors import ConanInvalidConfiguration
from conan.tools.layout import basic_layout
from conan.tools.files import get, copy, collect_libs, apply_conandata_patches, export_conandata_patches
from conan.tools.apple import is_apple_os
from conan.tools.gnu import AutotoolsToolchain, Autotools

import os

class AwgApple(ConanFile):
    name = "awg-apple"
    version = "3.1.6-x261222"
    settings = "os", "arch", "compiler"

    def export_sources(self):
        export_conandata_patches(self)

    @property
    def _upstream_version(self):
        return str(self.version).split("-")[0]

    @property
    def _goarch(self):
        arch_map = {
            "armv8": "arm64",
            "x86_64": "x86_64",
        }
        archs = str(self.settings.arch).split("|")
        return " ".join(arch_map.get(arch, arch) for arch in archs)

    @property
    def _deployment_target_vars(self):
        if self.settings.os == "iOS":
            return "miphoneos-version-min", "IPHONEOS_DEPLOYMENT_TARGET"
        return "mmacosx-version-min", "MACOSX_DEPLOYMENT_TARGET"

    def configure(self):
        self.settings.rm_safe("compiler.libcxx")
        self.settings.rm_safe("compiler.cppstd")

    def layout(self):
        basic_layout(self, build_folder=os.path.join(self.folders.source, "Sources/WireGuardKitGo"))

    def build_requirements(self):
        self.tool_requires("go/1.27.1")

    def validate(self):
        if not is_apple_os(self):
            raise ConanInvalidConfiguration(
                f"{self.name} v{self.version} does not support {self.settings.os}"
            )

    def source(self):
        get(self, f"https://github.com/amnezia-vpn/amneziawg-apple/archive/refs/tags/v{self._upstream_version}.zip",
            sha256="5b9062f9aefa4bdab6f54e9f325edc9276db255d7c3144be1947ad4b9425d997", strip_root=True
        )
        apply_conandata_patches(self)

    def generate(self):
        tc = AutotoolsToolchain(self)
        sdk = self.settings.get_safe("os.sdk", "macosx")
        tc.make_args = [
            f"ARCHS={self._goarch}",
            f"PLATFORM_NAME={sdk}"
        ]
        os_version = self.settings.get_safe("os.version")
        if os_version:
            flag_name, env_name = self._deployment_target_vars
            tc.make_args += [
                f"DEPLOYMENT_TARGET_CLANG_FLAG_NAME={flag_name}",
                f"DEPLOYMENT_TARGET_CLANG_ENV_NAME={env_name}",
                f"{env_name}={os_version}",
            ]
        tc.generate()

    def build(self):
        autotools = Autotools(self)
        autotools.make()
        autotools.make("version-header")

    def package(self):
        copy(self, "wireguard.h", src=self.build_folder, dst=os.path.join(self.package_folder, "include"))
        copy(self, "*.h", src=os.path.join(self.build_folder, "out"), dst=os.path.join(self.package_folder, "include"))
        copy(self, "*.a", src=os.path.join(self.build_folder, "out"), dst=os.path.join(self.package_folder, "lib"))

    def package_info(self):
        self.cpp_info.set_property("cmake_target_name", "amnezia::awg-apple")
        self.cpp_info.libs = collect_libs(self)
