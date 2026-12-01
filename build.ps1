# Builds KaiCanvas with its Docker images (docker/Dockerfile.devkit, docker/Dockerfile.host).
#   .\build.ps1             KaiCanvas.nro
#   .\build.ps1 inputtest   inputtest\KaiCanvas-input-test.nro
#   .\build.ps1 test        the host tests, with sanitizers and coverage
#   .\build.ps1 tsan        the saver's thread under ThreadSanitizer
#   .\build.ps1 gl          the GPU's ink against the CPU's
#   .\build.ps1 preview     the screens, to tests\preview\build\shots\*.png, and every touch target
#   .\build.ps1 clean
param([ValidateSet('nro', 'inputtest', 'test', 'tsan', 'gl', 'preview', 'clean')][string]$Target = 'nro')

$ErrorActionPreference = 'Stop'
$limits = @('--rm', '-m', '2g', '--memory-swap', '2g', '--cpus', '3')
$mount = @('-v', "${PSScriptRoot}:/src")
# The sanitizers need ASLR off, which Docker's default seccomp profile doesn't allow.
$sanitizers = @('--security-opt', 'seccomp=unconfined')

switch ($Target) {
    'nro'       { docker run @limits @mount -w /src kaicanvas-devkit timeout 900 make -j3 }
    'inputtest' { docker run @limits @mount -w /src/inputtest kaicanvas-devkit timeout 900 make -j3 }
    'test'      { docker run @limits @sanitizers @mount -w /src/tests kaicanvas-host timeout 1800 make coverage }
    'tsan'      { docker run @limits @sanitizers @mount -w /src/tests kaicanvas-host timeout 1200 make tsan }
    'gl'        { docker run @limits @sanitizers @mount -w /src/tests kaicanvas-host timeout 1200 make gl }
    'preview'   { docker run @limits @sanitizers @mount -w /src/tests/preview kaicanvas-host timeout 1200 make }
    'clean'     { docker run @limits @mount -w /src kaicanvas-devkit sh -c 'make clean; make -C inputtest clean; rm -rf tests/build tests/preview/build' }
}
if ($LASTEXITCODE -ne 0) { throw "Failed (exit code $LASTEXITCODE)." }
