# SmartCarOs Host Tests

## Build

```powershell
powershell -ExecutionPolicy Bypass -File tools/build_host.ps1
```

The script compiles `LIB`, all `BSW` modules, the host-side OS start/shutdown
kernel sources (with `tests/host/os_arch` HAL stubs), and
`tests/host/test_*.c` into `build/smartcaros_tests.exe`.

## Run

```powershell
powershell -ExecutionPolicy Bypass -File tools/build_host.ps1 -Run
```

Some Windows hosts enforce Device Guard / WDAC and refuse to launch freshly
built unsigned executables (`WinError 4551`). In that case the build itself is
the verification gate; run the tests on a permissive host or under WSL/Linux:

```sh
gcc -std=c99 -I LIB/libc -I LIB/bmc -I LIB/MemMap \
    -I BSW/Common/api $(find BSW -type d -name api -printf '-I %p ') \
    $(find LIB BSW -name '*.c') tests/host/test_*.c -o smartcaros_tests
./smartcaros_tests
```

## Coverage

- `test_lib.c` — `qn_*` memcpy/memset/string/rand, BMC atomics.
- `test_bsw.c` — Det, Com bit packing/RX/TX chain, ComXf, IpduM, MCAL,
  StbM/Tm, WdgM, Dem debounce, NvM round-trip, Vbl, Dcm session, Scm CPU load,
  AES-CMAC RFC 4493 vector, E2E Profile 01.
- `test_os_startup.c` — OS I1–I4: five-state machine/KDB-CCB-SN-Idle init,
  StartOS barriers/autostart/StartupHook/checks/CPU-failure, ShutdownOS ordered
  cleanup/ShutdownHook/invalid state, ControlIdle/Idle loop, mode resolution.
- `test_os_extensions.c` — J1–J4 OS extensions: TP budgets/peaks/ISR, ARTI
  256-entry ring/ORTI, DFX dump/stack trace/CRC snapshot, stack contexts,
  protection policies/reentry and hook registration.
- `test_bsw_dfx.c` — Scm DLT/Dem/XCP/NvM DFX integration and persistence.
- `test_bsw_services.c` — K1–K4 BSW services: EcuM state/wakeup/sleep, BswM
  rule priority/edge/multi-requester, StbM/Tm/IoHwAb, WdgM supervisors,
  Common utilities, Dfs files/permissions and Det per-module counting.
- `test_deferred_items.c` — deferred TCP/IPv6/TLS/TP/RTPS/gPTP/storage/Vbl items.
- `crypto_selftest.c` — standalone crypto/security suite (AES-CMAC, SHA-256,
  CTR, KeyM/CryIf/Csm, Fvm, SecOC, IdsM, E2E). It has its own `main` and is
  intentionally not matched by the `test_*.c` glob.
