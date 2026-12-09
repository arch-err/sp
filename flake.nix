{
  description = "Session Picker";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { self, nixpkgs }:
    let
      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];
      forAllSystems = nixpkgs.lib.genAttrs systems;
    in
    {
      packages = forAllSystems (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          sp = pkgs.callPackage ./nix/package.nix { };
        in
        {
          inherit sp;
          default = sp;
        }
      );

      apps = forAllSystems (
        system:
        let
          sp = {
            type = "app";
            program = nixpkgs.lib.getExe self.packages.${system}.sp;
            meta.description = "Session Picker";
          };
        in
        {
          inherit sp;
          default = sp;
        }
      );

      nixosModules.default = import ./nix/module.nix self;

      devShells = forAllSystems (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
        in
        {
          default = pkgs.mkShell {
            packages = with pkgs; [
              gcc
              pkg-config
              just
              python3
            ];
            buildInputs = with pkgs; [
              linux-pam
              libpng
              freetype
              fontconfig
            ];
          };
        }
      );

      checks = forAllSystems (system: {
        package = self.packages.${system}.sp;
        integration = nixpkgs.legacyPackages.${system}.callPackage ./nix/package.nix {
          doCheck = true;
        };
      });
      formatter = forAllSystems (system: nixpkgs.legacyPackages.${system}.nixfmt-tree);
    };
}
