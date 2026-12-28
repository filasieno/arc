{
  description = "arc — partial evaluator and CESK interpreter";

  inputs = {
    nixpkgs.url = "github:nixos/nixpkgs?ref=nixos-unstable";
  };

  outputs = { self, nixpkgs }:
  let
    systems = [ "x86_64-linux" "aarch64-linux" ];

    perSystem = system:
    let
      pkgs = import nixpkgs {
        inherit system;
        overlays = [
          (final: super: {
            llvmPackages = super.llvmPackages_latest;
          })
        ];
      };

      cmakeFlagsArray = ''cmakeFlagsArray+=(-DCMAKE_CXX_FLAGS="-fno-exceptions -fno-rtti")'';

      ak_gtest = pkgs.gtest.overrideAttrs (old: {
        stdenv = pkgs.llvmPackages.stdenv;
        preConfigure = cmakeFlagsArray;
      });

      pePkg = pkgs.llvmPackages.stdenv.mkDerivation {
        pname = "pe";
        description = "partial evaluator and CESK interpreter for sprite/routine IR";
        version = "0.0.1";
        src = ./pe;

        nativeBuildInputs = with pkgs; [
          clang
          clang-tools
          llvmPackages.llvm
          pkgconf
          ccache
        ] ++ [ ak_gtest ];

        buildInputs = with pkgs; [
          llvmPackages.libcxx
        ] ++ [ ak_gtest ];

        buildPhase = ''
          runHook preBuild
          make CONFIG=debug all
          runHook postBuild
        '';

        doCheck = false;
        checkPhase = ''
          runHook preCheck
          make test
          runHook postCheck
        '';

        installPhase = ''
          mkdir -p $out/bin
          cp build/pe $out/bin/pe
        '';
      };
    in
    {
      packages = {
        pe = pePkg;
        default = pePkg;
      };

      checks = {
        pe = pePkg.overrideAttrs (_old: {
          doCheck = true;
        });
      };

      devShells.default = pkgs.mkShell.override {
        stdenv = pkgs.llvmPackages.stdenv;
      } {
        nativeBuildInputs = with pkgs; [
          gnumake
          clang
          clang-tools
          llvmPackages.llvm
          pkg-config
          ccache
          nodejs
        ] ++ [ ak_gtest pkgs.gbenchmark ];

        buildInputs = with pkgs; [
          llvmPackages.libcxx
          liburing
          gbenchmark
          simdutf
        ];

        shellHook = ''
          export PROJECT_ROOT=$(git rev-parse --show-toplevel)
          export PE_ROOT="$PROJECT_ROOT/pe"
          export CXX="clang++"
          export PKG_CONFIG_PATH="${ak_gtest.dev}/lib/pkgconfig:$PKG_CONFIG_PATH"
          export PS1='\[\033[1;33m\](arc)\[\033[0m\] \[\033[1;32m\][\w]\[\033[0m\] $ '
        '';
      };
    };

    each = nixpkgs.lib.genAttrs systems perSystem;
  in
  {
    packages = nixpkgs.lib.mapAttrs (_: v: v.packages) each;
    checks = nixpkgs.lib.mapAttrs (_: v: v.checks) each;
    devShells = nixpkgs.lib.mapAttrs (_: v: v.devShells) each;
  };
}
