self:
{
  config,
  lib,
  pkgs,
  ...
}:
let
  cfg = config.programs.sp;
in
{
  options.programs.sp = {
    enable = lib.mkEnableOption "Session Picker";
    package = lib.mkOption {
      type = lib.types.package;
      default = self.packages.${pkgs.stdenv.hostPlatform.system}.sp;
      description = "The Session Picker package to install.";
    };
  };

  config = lib.mkIf cfg.enable {
    environment.systemPackages = [ cfg.package ];
    security.pam.services.sp = { };
  };
}
