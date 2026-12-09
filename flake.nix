{
  description = "Session Picker";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
      dependencies = with pkgs; [ linux-pam libpng freetype fontconfig ];
    in {
      packages.${system}.default = pkgs.stdenv.mkDerivation {
        pname = "sp";
        version = "0.1.0";
        src = nixpkgs.lib.cleanSource self;
        nativeBuildInputs = with pkgs; [ pkg-config just python3 ];
        buildInputs = dependencies;
        buildPhase = "just build";
        installPhase = ''
          mkdir -p $out/bin
          cp build/sp build/sp-auth $out/bin/
        '';
        meta.mainProgram = "sp";
      };
      devShells.${system}.default = pkgs.mkShell {
        packages = with pkgs; [ gcc pkg-config just python3 ];
        buildInputs = dependencies;
      };
    };
}
