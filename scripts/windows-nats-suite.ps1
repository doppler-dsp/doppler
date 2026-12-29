#Requires -Version 7.0
<#
.SYNOPSIS
    make test on Windows with bootstrap.toml's NATS broker up, and the
    nats:// tests held to have run.

.DESCRIPTION
    Four C tests need a JetStream broker on 127.0.0.1:4222 and skip without
    one, and ctest counts a skip as a pass, so a Windows job without a broker
    was green and had tested none of them (#3907). Every Windows job that runs
    the C suite runs it through this script, so the list of the four, $Need
    below, exists once.

    It expects the nats group installed, as a contributor installs it:

        jrx install-deps -Group nats

    winget puts nats-server on the User PATH, which a shell that was already
    open does not have, so the Machine and User PATH are read again when the
    program is not found. Its version must be the one [nats.winget] pins:
    install-deps leaves another version that is already installed as it is,
    with a warning only.

    make test is run between make nats-up and make nats-down. The broker is
    stopped whatever make test did.

.PARAMETER Log
    Where make test's output is kept, for a caller that reads more from it.

.NOTES
    Exits with 0 when make test passed and the four ran. Anything else prints
    a GitHub ::error:: line naming it and exits with 1.
#>
[CmdletBinding()]
param([string]$Log = (Join-Path ([IO.Path]::GetTempPath()) 'make-test.log'))

$Need = 'test_wfm_sink', 'test_stream_nats_core', 'test_stream_nats_close',
        'test_tlm_sink'

function Stop-Suite([string]$Why) {
    Write-Output "::error::$Why"
    exit 1
}

$root = Split-Path $PSScriptRoot
$pin = [regex]::Match((Get-Content -Raw (Join-Path $root 'bootstrap.toml')),
    '(?ms)^\[nats\.winget\."NATSAuthors\.NATSServer"\]\r?\n(?:#[^\n]*\n)*version = "([0-9.]+)"').Groups[1].Value
if (-not $pin) { Stop-Suite 'bootstrap.toml pins no nats-server for winget' }

if (-not (Get-Command nats-server -ErrorAction Ignore)) {
    $env:Path += ';' + (('Machine', 'User' | ForEach-Object {
        [Environment]::GetEnvironmentVariable('Path', $_) }) -join ';')
}
$exe = Get-Command nats-server -CommandType Application -ErrorAction Ignore |
    Select-Object -First 1
if (-not $exe) { Stop-Suite 'no nats-server: install-deps -Group nats installs it' }
$have = "$(& $exe.Source --version)"
Write-Output "$have at $($exe.Source)"
if ($have -notmatch "v$([regex]::Escape($pin))$") {
    Stop-Suite "nats-server is '$have', and bootstrap.toml pins $pin" }

make nats-up
if ($LASTEXITCODE -ne 0) { Stop-Suite "make nats-up exited $LASTEXITCODE" }
# A broker that does not answer is red, before the suite or after it: the work
# queues were then not checked (nats_streams.py). For this suite only: the
# environment is the caller's too, and a later make test-python, with the
# broker stopped, would be refused.
$was = $env:NATS_STREAMS_REQUIRE
$env:NATS_STREAMS_REQUIRE = '1'
make test 2>&1 | Tee-Object -FilePath $Log
$rc = $LASTEXITCODE
$env:NATS_STREAMS_REQUIRE = $was
make nats-down
if ($rc -ne 0) { Stop-Suite "make test exited $rc" }

$t = Get-Content $Log
$not = @($Need | Where-Object {
    -not ($t -match "Test\s+#\d+: $_ \.+\s+Passed") })
if ($not) { Stop-Suite "did not run, with a broker up: $($not -join ', ')" }
Write-Output "ran with the broker: $($Need -join ', ')"
exit 0
