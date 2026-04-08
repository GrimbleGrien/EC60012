New-Item -ItemType Directory -Force networking-file-system\v2\bin,networking-file-system\v2\state,networking-file-system\v2\data\ss1 | Out-Null
$cc = 'gcc'
$flags = @('-Wall', '-Wextra', '-O2', '-Iinclude', '-pthread', '-static')
$libs = @('-lws2_32')
Set-Location networking-file-system\v2
& $cc @flags -o bin/nm src/util.c src/config.c src/pvm_agent.c src/state_store.c src/lock_manager.c src/nm.c @libs
& $cc @flags -o bin/ss src/util.c src/config.c src/pvm_agent.c src/ss.c @libs
& $cc @flags -o bin/client src/util.c src/config.c src/pvm_agent.c src/client.c @libs
& $cc @flags -o bin/test_lock tests/test_lock.c src/lock_manager.c src/util.c @libs
& $cc @flags -o bin/test_config tests/test_config.c src/config.c
& $cc @flags -o bin/test_state tests/test_state.c src/state_store.c src/config.c
