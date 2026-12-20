# Commands

## Recommended Validation Commands

The following commands are recommended to validate the implementation:

```powershell
.\scripts\quality\check-native-tests.ps1
```

Expected result: All tests pass.

```powershell
pio test -e native
```

Expected: 42 tests pass.

## Runtime Validation Commands (Not Executed)

```powershell
pio run
```

These commands were not executed in this run due to time constraints.
