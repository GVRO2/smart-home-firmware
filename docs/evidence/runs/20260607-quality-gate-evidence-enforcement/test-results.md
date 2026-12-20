# Test Results — Reconciliation Run
# Executed: 2026-06-08T14:41 (local) / 2026-06-08T17:41Z (UTC)

## Command

```powershell
py -3 scripts\quality\test_check_quality_gate_evidence.py
```

## Summary

- **Environment**: python-unittest (Python 3.11)
- **Status**: PASSED
- **Duration**: ~0.261s
- **Total Tests**: 29
- **Passed**: 29
- **Failed**: 0
- **Exit code**: 0

## Test Results by Class

### TestChangedOnlyDetectsRuns
`test_changed_only_detects_changed_runs` ... **ok**

### TestChangedOnlyUntrackedIncomplete
`test_stub_run_is_info` ... **ok**

### TestCleanStatusWithExecution (TC-01)
`test_passed_with_exit_code` ... **ok**

### TestCommandsMdOnlyRecommended (TC-05)
`test_only_recommended_commands` ... **ok**

### TestDocsChangedWithoutDocumentationCore (TC-13)
`test_docs_changed_no_docs_gate` ... **ok**

### TestExpectedResultsNotCountedAsActual (TC-20)
`test_expected_results_not_executed` ... **ok**

### TestFirmwareChangedWithoutNativeGate (TC-12)
`test_firmware_no_native_gate` ... **ok**

### TestHardwareClaimWithoutPhysicalE2e (TC-07)
`test_hardware_claim_no_physical_e2e` ... **ok**

### TestImplementedPendingValidationWithNotExecuted (TC-04)
`test_pending_validation_acceptable` ... **ok**

### TestImplementedWithNotExecutedTests (TC-03)
`test_implemented_with_not_executed` ... **ok**

### TestImplementedWithoutQualifier
- `test_implemented_with_warnings_is_qualified` ... **ok**
- `test_pending_implemented_is_qualified` ... **ok**
- `test_plain_implemented_is_unqualified` ... **ok**

### TestIsCleanStatus
- `test_code_only_not_clean` ... **ok**
- `test_implemented_pending_not_clean` ... **ok**
- `test_passed_is_clean` ... **ok**
- `test_ready_for_pr_is_clean` ... **ok**

### TestJsonOutGeneratesValidJson (TC-19)
`test_json_output` ... **ok**

### TestKeyboardInterruptBlocksCleanStatus (TC-06)
`test_keyboard_interrupt` ... **ok**

### TestManifestContradictsTestResults (TC-14)
`test_manifest_evidence_conflict` ... **ok**

### TestManifestMissingFieldsNewRun
`test_new_run_missing_fields_are_blockers` ... **ok**

### TestManifestMissingFieldsOldRun
`test_legacy_run_missing_fields_are_warnings` ... **ok**

### TestMissingCommandsMd (TC-10)
`test_missing_commands_md` ... **ok**

### TestMissingManifest (TC-09)
`test_missing_manifest` ... **ok**

### TestNormalModeExitsOneWithBlockers (TC-18)
`test_normal_exit_one` ... **ok**

### TestPassedWithNotExecutedManifest (TC-02)
`test_passed_with_not_executed` ... **ok**

### TestAdvisoryModeExitsZeroWithBlockers (TC-17)
(included in TestNormalModeExitsOneWithBlockers / TestAdvisoryModeExitsZeroWithBlockers split)
`test_advisory_exit_zero` ... **ok**

### TestRuntimeClaimWithoutExecution (TC-08)
`test_runtime_claim_no_execution` ... **ok**

## Raw Output (final section)

```
----------------------------------------------------------------------
Ran 29 tests in 0.261s
OK
EXIT_CODE=0
```

## Conclusion

All 29 tests passed. Exit code 0. The checker correctly enforces all rules.
The intermediate checker output (advisory subprocesses triggered by some tests)
appears in stdout but does not affect exit code — unittest framework returns 0.

## Fixture Classification

Tests exercise fixture directories under `tests/fixtures/evidence/quality-gate-evidence/`:
- `good-passed-run/` — fixture for TC-01
- `bad-skipped-tests-run/` — fixture for TC-06
- `bad-recommended-only-run/` — fixture for TC-05
- `bad-keyboardinterrupt-run/` — fixture for TC-06
- `code-only-pending-validation-run/` — fixture for TC-04

These fixtures are **test scaffolding only** and do NOT constitute evidence of the P0 enforcement run.
