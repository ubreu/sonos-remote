{pkgs, ...}: {
  packages = [
    pkgs.platformio # pio run / upload / device monitor
    pkgs.clang-tools # clang-format, clangd
  ];

  # `treefmt` formats the C++ sources (.clang-format) and the Nix files.
  treefmt.enable = true;
  treefmt.programs.clang-format.enable = true;
  treefmt.programs.alejandra.enable = true;
  treefmt.settings.global.excludes = ["lib/TinyXML2/*"];

  scripts.build.text = "pio run -e sticks3";
  scripts.upload.text = "pio run -e sticks3 -t upload";
  scripts.monitor.text = "pio device monitor -b 115200";
  scripts.host-tests.text = ''"$(git rev-parse --show-toplevel)/tests/run.sh"'';
}
