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

  # `build` builds every device; `build stopwatch` (or several names) only those.
  scripts.build.text = ''
    if [ $# -eq 0 ]; then set -- sticks3 stopwatch; fi
    args=()
    for device in "$@"; do args+=(-e "$device"); done
    pio run "''${args[@]}"
  '';
  # `upload` flashes one device: `upload stopwatch`; defaults to sticks3.
  scripts.upload.text = ''
    device="''${1:-sticks3}"
    shift || true
    pio run -e "$device" -t upload "$@"
  '';
  scripts.monitor.text = "pio device monitor -b 115200";
  scripts.host-tests.text = ''"$(git rev-parse --show-toplevel)/tests/run.sh"'';
}
