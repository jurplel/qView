{
  lib,
  stdenv,
  cmake,
  ninja,
  libx11,
  qt6,
}:

let
  qtInputs = [
    qt6.qtbase
    qt6.qtimageformats
    qt6.qtsvg
    qt6.qtwayland
  ];
in
stdenv.mkDerivation (finalAttrs: {
  pname = "qview";
  version = "7.0";

  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions [
      ../CMakeLists.txt
      ../LICENSE
      ../dist/linux
      ../i18n
      ../resources
      ../src
      ../tests
    ];
  };

  strictDeps = true;

  nativeBuildInputs = [
    cmake
    ninja
    qt6.qttools
    qt6.wrapQtAppsHook
  ];

  buildInputs = [ libx11 ] ++ qtInputs;

  passthru.qtPluginPath = lib.makeSearchPath qt6.qtbase.qtPluginPrefix qtInputs;

  # The test target recompiles the application. Enable it for flake checks.
  doCheck = false;
  cmakeFlags = [ (lib.cmakeBool "BUILD_TESTS" finalAttrs.doCheck) ];

  preCheck = ''
    export QT_QPA_PLATFORM=offscreen
    export CTEST_OUTPUT_ON_FAILURE=1
  '';

  meta = {
    description = "Practical and minimal image viewer";
    homepage = "https://interversehq.com/qview/";
    license = lib.licenses.gpl3Plus;
    mainProgram = "qview";
    platforms = lib.platforms.linux;
  };
})
