$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

./bin/test_lock
./bin/test_config
./bin/test_state
