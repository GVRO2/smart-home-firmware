# Commands Executed — Reconciliation Run
# Executed: 2026-06-08T14:41 (local) / 2026-06-08T17:41Z (UTC)
# Reconciliation of: 20260607-quality-gate-evidence-enforcement

---

## 1. Unit Tests

```powershell
py -3 scripts\quality\test_check_quality_gate_evidence.py
```

**Raw output (last 3 lines)**:
```
Ran 29 tests in 0.261s
OK
EXIT_CODE=0
```

**Result**: 29/29 tests passed
**Exit code**: 0

---

## 2. Advisory Check — Specific Run (wifi/IP payload)

```powershell
py -3 scripts\quality\check_quality_gate_evidence.py --run docs\evidence\runs\20260607-firmware-known-wifi-networks-and-ip-payload --advisory --json-out docs\audit\tmp\quality-gate-evidence-device-network-address-20260607.json
```

**Raw output**:
```
======================================================================
Run: C:\Users\KABUM\IdeaProjects\home-ai-room-observer-esp32\docs\evidence\runs\20260607-firmware-known-wifi-networks-and-ip-payload
Status declared: FIRMWARE_KNOWN_WIFI_AND_IP_PAYLOAD_IMPLEMENTED
Scope: firmware-wifi-selection-and-ip-payload-only
Blockers: 2  Warnings: 1  Info: 2

  [BLOCKER] HARDWARE_CLAIM_WITHOUT_PHYSICAL_E2E
     Evidence claims hardware/physical validation but physicalE2eExecuted=false in manifest.

  [BLOCKER] RUNTIME_CLAIM_WITHOUT_EXECUTION
     Evidence claims runtime validation but runtimeValidationExecuted=false in manifest.

  [WARNING] MANIFEST_MISSING_FIELD
     manifest.json is missing required field: 'qualityGatesSkipped'.

  [INFO]    RECOMMENDED_COMMANDS_CORRECTLY_SEPARATED
     commands.md contains 1 recommended/not-executed block(s) and 3 executed block(s).

  [INFO]    NATIVE_TESTS_NOT_HARDWARE_VALIDATION
     Firmware code changed. Native tests validate compile-time logic only.

======================================================================
QUALITY_GATE_EVIDENCE_ADVISORY_FINDINGS
Runs checked: 1
Blockers: 2
Warnings: 1
Info: 2
Exit code: 0 because advisory mode is enabled

JSON report written to: docs\audit\tmp\quality-gate-evidence-device-network-address-20260607.json
EXIT_CODE=0
```

**Result**: QUALITY_GATE_EVIDENCE_ADVISORY_FINDINGS
**Exit code**: 0 (advisory mode)

---

## 3. Advisory Check — Changed Only

```powershell
py -3 scripts\quality\check_quality_gate_evidence.py --changed-only --advisory --json-out docs\audit\tmp\quality-gate-evidence-changed-only-20260607.json
```

**Raw output**:
```
======================================================================
Run: .../20260607-quality-gate-evidence-enforcement
Status declared: QUALITY_GATE_EVIDENCE_ENFORCEMENT_ADVISORY_IMPLEMENTED_WITH_EXPECTED_FINDINGS
Scope: governance-quality-gate-evidence-validation-only
Blockers: 2  Warnings: 0  Info: 0

  [BLOCKER] INTERRUPTED_GATE_USER_INTERRUPTION
     Evidence contains an interruption indicator but status is a clean claim.

  [BLOCKER] HARDWARE_CLAIM_WITHOUT_PHYSICAL_E2E
     Evidence claims hardware/physical validation but physicalE2eExecuted=false.

======================================================================
Run: .../20260531-2117-firmware-approval-review-physical
Status declared: UNKNOWN
Blockers: 1

  [BLOCKER] MISSING_MANIFEST

======================================================================
Run: .../20260531-2137-firmware-approval-review-physical
Status declared: UNKNOWN
Blockers: 1

  [BLOCKER] MISSING_MANIFEST

======================================================================
QUALITY_GATE_EVIDENCE_ADVISORY_FINDINGS
Runs checked: 3
Blockers: 4
Warnings: 0
Info: 0
Exit code: 0 because advisory mode is enabled

JSON report written to: docs\audit\tmp\quality-gate-evidence-changed-only-20260607.json
EXIT_CODE=0
```

**Result**: QUALITY_GATE_EVIDENCE_ADVISORY_FINDINGS
**Exit code**: 0 (advisory mode)
**Runs checked**: 3 (this run + 2 legacy physical runs)

---

## 4. JSON Validation

```powershell
python -m json.tool docs\audit\tmp\quality-gate-evidence-device-network-address-20260607.json
```

**Exit code**: 0 — Valid JSON ✅

```powershell
python -m json.tool docs\audit\tmp\quality-gate-evidence-changed-only-20260607.json
```

**Exit code**: 0 — Valid JSON ✅

---

## 5. Git Checks

```powershell
git diff --check
```

**Output**: (no output — no whitespace errors)
**Exit code**: 0 ✅

```powershell
git status --short
```

**Output**:
```
?? docs/audit/tmp/quality-gate-evidence-changed-only-20260607.json
?? docs/audit/tmp/quality-gate-evidence-device-network-address-20260607.json
?? docs/evidence/runs/20260607-quality-gate-evidence-enforcement/
?? docs/governance/gate-registry.yaml
?? scripts/quality/__pycache__/
?? scripts/quality/check_quality_gate_evidence.py
?? scripts/quality/test_check_quality_gate_evidence.py
?? tests/
```

**Exit code**: 0 ✅
All changes are new untracked files. No modifications to existing tracked files.

---

## NOT EXECUTED — Scripts Not Found in Repo (TOOLING_GAP)

The following scripts were specified in prior validation requirements but do not exist in this repository:

```powershell
# NOT_EXECUTED — TOOLING_GAP: SCRIPT_NOT_FOUND
py -3 scripts\quality\check_evidence_run_consistency.py --changed-only
```

Reason: `check_evidence_run_consistency.py` does not exist in `scripts/quality/`.

```powershell
# NOT_EXECUTED — TOOLING_GAP: SCRIPT_NOT_FOUND
py -3 scripts\quality\check_evidence_reference_policy.py
```

Reason: `check_evidence_reference_policy.py` does not exist in `scripts/quality/`.

```powershell
# NOT_EXECUTED — TOOLING_GAP: SCRIPT_NOT_FOUND
py -3 scripts\quality\check_evidence_redirect_registry.py
```

Reason: `check_evidence_redirect_registry.py` does not exist in `scripts/quality/`.

```powershell
# NOT_EXECUTED — TOOLING_GAP: SCRIPT_NOT_FOUND
py -3 scripts\quality\check_documentation_status_consistency.py
```

Reason: `check_documentation_status_consistency.py` does not exist in `scripts/quality/`.

```powershell
# NOT_EXECUTED — TOOLING_GAP: SCRIPT_NOT_FOUND
.\scripts\governance\run-profile.ps1 -Profile documentation-core
```

Reason: `run-profile.ps1` does not exist in `scripts/governance/`.

---

## NOT EXECUTED — Run Path Referenced in Reconciliation Mission

The reconciliation mission references `docs\evidence\runs\20260607-device-network-address-from-mqtt` as the target run. This path does **not exist** in the repository.

The actual run checked is: `docs\evidence\runs\20260607-firmware-known-wifi-networks-and-ip-payload`

This discrepancy is documented here. The advisory check was executed against the real existing run.
