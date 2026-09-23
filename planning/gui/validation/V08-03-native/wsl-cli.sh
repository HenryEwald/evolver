#!/bin/sh
# V08-03 WSL CLI: generated vs handwritten tube, original vs re-emitted twointor.
V=planning/gui/validation/V08-03-native
export EVOLVERPATH="$PWD/fe:$PWD/doc"
run() { build-wsl/bin/evolver -p1 -x "$1" < "$2" 2>&1 | grep -o "V08P.*" > "$3"; }
run $V/v08-periodic-generated.fe $V/v08-cli-tube.cmd $V/cli-wsl-tube-generated.txt
run planning/gui/fixtures/authoring/v08-periodic-handwritten.fe $V/v08-cli-tube.cmd $V/cli-wsl-tube-handwritten.txt
run fe/twointor.fe $V/v08-cli-twointor.cmd $V/cli-wsl-twointor-original.txt
run $V/twointor-reemitted.fe $V/v08-cli-twointor.cmd $V/cli-wsl-twointor-reemitted.txt
cmp $V/cli-wsl-tube-generated.txt $V/cli-wsl-tube-handwritten.txt && echo "tube generated = handwritten"
cmp $V/cli-wsl-twointor-original.txt $V/cli-wsl-twointor-reemitted.txt && echo "twointor original = re-emitted"
