{
  description = "ZMK v0.3 (Zephyr 3.5) self-contained development environment on Apple Silicon macOS";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    zephyr-nix = {
      url = "github:adisbladis/zephyr-nix";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs =
    {
      self,
      nixpkgs,
      zephyr-nix,
    }:
    let
      system = "aarch64-darwin";
      pkgs = nixpkgs.legacyPackages.${system};
      zephyr = zephyr-nix.lib.mkZephyr { inherit pkgs; };

      zephyrSdk = zephyr.sdks."0_16".sdk.override {
        targets = [
          "arm-zephyr-eabi"
          "xtensa-espressif_esp32_zephyr-elf"
          "xtensa-espressif_esp32s2_zephyr-elf"
          "xtensa-espressif_esp32s3_zephyr-elf"
          "riscv64-zephyr-elf"
        ];
      };

      # Compatibility shim for legacy Zephyr 3.5 / nanopb imports of pkg_resources
      # removed in setuptools >= 82.
      pkgResourcesCompat = pkgs.python3Packages.buildPythonPackage {
        pname = "pkg-resources-compat";
        version = "0.1.0";
        format = "other";
        dontUnpack = true;
        installPhase = ''
          mkdir -p "$out/${pkgs.python3.sitePackages}"
          cat > "$out/${pkgs.python3.sitePackages}/pkg_resources.py" <<'EOF'
          from importlib import metadata as _metadata
          from importlib import resources as _resources


          def resource_filename(package_or_requirement, resource_name):
              return str(_resources.files(package_or_requirement).joinpath(resource_name))


          class _Dist:
              def __init__(self, dist):
                  self.project_name = dist.metadata.get("Name", "")
                  self.version = dist.version


          working_set = [_Dist(d) for d in _metadata.distributions()]
          EOF
        '';
      };

      pythonEnv = pkgs.python3.withPackages (
        ps:
        (with ps; [
          # Zephyr 3.5 requirements-base.txt
          west
          pyelftools
          pyyaml
          pykwalify
          packaging
          progress
          psutil
          pyserial
          requests
          anytree
          intelhex
          # ZMK Studio & Zephyr requirements-extras.txt
          protobuf
          grpcio-tools
          pillow
          zcbor
        ])
        ++ [ pkgResourcesCompat ]
      );
    in
    {
      devShells.${system}.default = pkgs.mkShell {
        name = "zmk-v0.3";

        packages = [
          zephyrSdk
          pythonEnv
          pkgs.cmake
          pkgs.ninja
          pkgs.dtc
          pkgs.gperf
          pkgs.protobuf
          pkgs.dfu-util
          pkgs.esptool
          pkgs.just
        ];

        # Keep Zephyr resolution and SDK lookup self-contained without
        # `west zephyr-export` or `~/.cmake/packages/`.
        # To also keep Zephyr's CMake cache inside the repository, run once:
        #   west config --local build.cmake-args -- "-DUSER_CACHE_DIR=$PWD/.cache/zephyr"
        shellHook = ''
          export ZEPHYR_BASE="$PWD/zephyr"
          export ZEPHYR_TOOLCHAIN_VARIANT="zephyr"
          export ZEPHYR_SDK_INSTALL_DIR="${zephyrSdk}"
        '';
      };

      checks.${system}.devShell = self.devShells.${system}.default;
    };
}
