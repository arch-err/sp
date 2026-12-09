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
  nss_wrapper,
  doCheck ? false,
}:

stdenv.mkDerivation {
  pname = "sp";
  version = "0.1.0";

  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions (
      [
        ../src
        ../assets
        ../tools
        ../Justfile
        ../LICENSE
      ]
      ++ lib.optionals doCheck [ ../tests ]
    );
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
  inherit doCheck;
  nativeCheckInputs = lib.optionals doCheck [ nss_wrapper ];
  checkPhase = lib.optionalString doCheck ''
    runHook preCheck
    # Sandbox accounts have no interactive shell. Supply a test-only account
    # database so the shell-return test exercises the real session launcher.
    printf 'sp-test:x:%s:%s:Test user:%s:%s\n' "$(id -u)" "$(id -g)" "$TMPDIR" "$SHELL" > "$TMPDIR/passwd"
    printf 'sp-test:x:%s:\n' "$(id -g)" > "$TMPDIR/group"
    NSS_WRAPPER_PASSWD="$TMPDIR/passwd" NSS_WRAPPER_GROUP="$TMPDIR/group" \
      LD_PRELOAD=${lib.getLib nss_wrapper}/lib/libnss_wrapper.so python3 tests/run.py
    runHook postCheck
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
