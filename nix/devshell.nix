{
  mkShell,
  qview,
  clang-tools,
}:

mkShell {
  inputsFrom = [ qview ];
  packages = [ clang-tools ];

  QT_PLUGIN_PATH = qview.qtPluginPath;
}
