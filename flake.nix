{
  description = "Aloe programming language and formatter";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs =
    { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
      ocamlPkgs = pkgs.ocamlPackages;

      cppTools = with pkgs; [
        clang
        llvm
        xmake
      ];

      ocamlTools = with ocamlPkgs; [
        ocaml
        dune_3
        menhir
        ounit2
      ];
    in
    {
      packages.${system} = {
        aloe = pkgs.stdenvNoCC.mkDerivation {
          pname = "aloe";
          version = "0.1.0";
          src = ./.;

          nativeBuildInputs = cppTools ++ [ pkgs.glibc.static ];

          buildPhase = ''
            export HOME=$TMPDIR
            rm -rf .xmake build
            xmake f -m release -y
            xmake build aloe aloe-lib
          '';

          installPhase = ''
            mkdir -p $out/bin $out/lib $out/include
            cp build/linux/x86_64/release/aloe $out/bin/aloe
            cp build/linux/x86_64/release/libaloe-lib.a $out/lib/libaloe.a
            cp src/aloe.h $out/include/aloe.h
          '';
        };

        aloe-fmt = ocamlPkgs.buildDunePackage {
          pname = "aloe-fmt";
          version = "0.1.0";
          src = ./fmt;

          nativeBuildInputs = [ ocamlPkgs.menhir ];
          buildInputs = [ pkgs.glibc.static ];
        };

        aloe-bundle = pkgs.symlinkJoin {
          name = "aloe-bundle";
          paths = [
            self.packages.${system}.aloe
            self.packages.${system}.aloe-fmt
          ];
        };
      };

      checks.${system} = {
        aloe-test = pkgs.stdenvNoCC.mkDerivation {
          pname = "aloe-test";
          version = "0.1.0";
          src = ./.;

          nativeBuildInputs = cppTools;

          buildPhase = ''
            export HOME=$TMPDIR
            rm -rf .xmake build
            xmake f -m debug --ldflags="-shared-libsan" -y
            xmake build aloe-test
          '';

          doCheck = true;
          checkPhase = ''
            xmake test -v
          '';

          installPhase = ''
            touch $out
          '';
        };

        aloe-fmt-test = self.packages.${system}.aloe-fmt.overrideAttrs {
          # skip static linking
          buildInputs = [ ];
          outputs = [ "out" ];

          doCheck = true;
          checkInputs = [ ocamlPkgs.ounit2 ];

          buildPhase = ''
            true
          '';

          installPhase = ''
            touch $out
          '';
        };
      };

      apps.${system} = {
        default = {
          type = "app";
          program = "${self.packages.${system}.aloe}/bin/aloe";
        };
        fmt = {
          type = "app";
          program = "${self.packages.${system}.aloe-fmt}/bin/aloe-fmt";
        };
      };

      devShells.${system}.default = pkgs.mkShell {
        packages = cppTools ++ ocamlTools ++ [ pkgs.clang-tools ];
      };
    };
}
