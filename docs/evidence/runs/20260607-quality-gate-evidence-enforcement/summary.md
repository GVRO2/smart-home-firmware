# Summary — Quality Gate Evidence Enforcement

## Run ID

`20260607-quality-gate-evidence-enforcement`

## Status Final

```
QUALITY_GATE_EVIDENCE_ENFORCEMENT_ADVISORY_IMPLEMENTED_WITH_EXPECTED_FINDINGS
```

## Problema Resolvido

Agentes estavam declarando `PASSED`, `IMPLEMENTED`, `VALIDATED`, `READY_FOR_PR` e similares mesmo quando:
- Quality gates obrigatórios não foram executados
- Comandos estavam apenas em seções "Recommended" do `commands.md`
- O manifest contradizia os resultados de evidência
- Gates foram interrompidos por `KeyboardInterrupt` ou timeout
- Claims de hardware/runtime validation existiam sem execução real

## O que foi implementado

### Script principal

`scripts/quality/check_quality_gate_evidence.py`

Validador de consistência de evidence runs com:
- 7 regras centrais de validação
- 3 severidades: BLOCKER, WARNING, INFO
- Inferência de gates obrigatórios por escopo (backend/firmware/docs)
- Parser de `commands.md` que diferencia EXECUTED de RECOMMENDED
- Validação de schema do manifest
- Saída textual + JSON (`--json-out`)
- Modo advisory (`--advisory`) com exit 0 independente de blockers
- `--changed-only` via `git status --porcelain`

### Testes

`scripts/quality/test_check_quality_gate_evidence.py`

29 testes unitários — 29/29 passando.

### Fixtures

`tests/fixtures/evidence/quality-gate-evidence/`
- `good-passed-run/` — run correta (deve passar sem blockers)
- `bad-skipped-tests-run/` — backend mudou, testes não executados
- `bad-recommended-only-run/` — todos os comandos são "Recommended"
- `bad-keyboardinterrupt-run/` — gate interrompido por KeyboardInterrupt
- `code-only-pending-validation-run/` — uso correto de status pending

### Governança

`docs/governance/gate-registry.yaml` — gate registrado como advisory, blocking=false.

## Achados esperados detectados

### Run: `20260607-firmware-known-wifi-networks-and-ip-payload`

| Severidade | Código | Descrição |
|---|---|---|
| BLOCKER | `HARDWARE_CLAIM_WITHOUT_PHYSICAL_E2E` | validation-results.md menciona hardware mas physicalE2eExecuted=false |
| BLOCKER | `RUNTIME_CLAIM_WITHOUT_EXECUTION` | validation-results.md menciona runtime validation mas runtimeValidationExecuted=false |
| WARNING | `MANIFEST_MISSING_FIELD` | Campo `qualityGatesSkipped` ausente no manifest |
| INFO | `RECOMMENDED_COMMANDS_CORRECTLY_SEPARATED` | 1 bloco recommended, 3 executados — separação correta |
| INFO | `NATIVE_TESTS_NOT_HARDWARE_VALIDATION` | Lembrete: native tests ≠ hardware validation |

### Run: `--changed-only`

Detectou 2 runs antigas sem `manifest.json`:
- `20260531-2117-firmware-approval-review-physical`
- `20260531-2137-firmware-approval-review-physical`

Ambas receberam `BLOCKER: MISSING_MANIFEST` em modo advisory.

## Scope deste run

- Somente governança e tooling
- Nenhum código de produto alterado
- Nenhuma evidence run antiga alterada
- Nenhum hardware envolvido
- Nenhum backend envolvido
