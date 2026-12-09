{
  lib,
  stdenv,
  pkg-config,
  just,
  python3,
  makeWrapper,
  linux-pam,
  libpng,
  freetype,
  fontconfig,
  uwsm,
}:

stdenv.mkDerivation {
  pname = "sp";
  version = "0.1.0";

  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions [
      ../src
      ../assets
      ../tools
      ../Justfile
      ../LICENSE
    ];
  };

  nativeBuildInputs = [
    pkg-config
    just
    python3
    makeWrapper
  ];
  buildInputs = [
    linux-pam
    libpng
    freetype
    fontconfig
  ];
  buildPhase = ''
    runHook preBuild
    just build
    runHook postBuild
  '';
  installPhase = ''
    runHook preInstall
    install -Dm755 build/sp "$out/bin/sp"
    install -Dm755 build/sp-auth "$out/bin/sp-auth"
    install -Dm644 LICENSE "$out/share/doc/sp/LICENSE"
    runHook postInstall
  '';
  postFixup = ''
    wrapProgram "$out/bin/sp" --prefix PATH : ${lib.makeBinPath [ uwsm ]}
  '';

  meta = {
    description = "A terminal session picker with an optional PAM password gate";
    homepage = "https://git.3rr.dev/arch-err/sp";
    license = lib.licenses.mit;
    platforms = lib.platforms.linux;
    mainProgram = "sp";
  };
}
