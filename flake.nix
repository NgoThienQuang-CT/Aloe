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
        glibc.static
      ];

      ocamlTools = with ocamlPkgs; [
        ocaml
        dune_3
        menhir
      ];
    in
    {
      packages.${system} = {
        aloe = pkgs.stdenvNoCC.mkDerivation {
          pname = "aloe";
          version = "0.1.0";
          src = ./.;

          nativeBuildInputs = cppTools;

          buildPhase = ''
            export HOME=$TMPDIR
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
        };

        aloe-bundle = pkgs.symlinkJoin {
          name = "aloe-bundle";
          paths = [
            self.packages.${system}.aloe
            self.packages.${system}.aloe-fmt
          ];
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
