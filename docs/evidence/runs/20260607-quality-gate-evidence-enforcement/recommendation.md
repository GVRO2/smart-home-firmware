# Recommendation

## Status recomendado para a frente

```
QUALITY_GATE_EVIDENCE_ENFORCEMENT_ADVISORY_IMPLEMENTED_WITH_EXPECTED_FINDINGS
```

Justificativa: O checker funciona corretamente, detectou problemas reais nas evidence runs existentes, e está operando em modo advisory conforme planejado. Os findings são esperados e desejados — o objetivo da frente é exatamente detectar essas inconsistências.

---

## Próximos passos recomendados

### 1. Registrar o checker no script de approval review (opcional)

Adicionar ao `scripts/governance/run-firmware-approval-review.ps1` como gate advisory:

```powershell
# Advisory only — does not fail the approval review
py -3 scripts\quality\check_quality_gate_evidence.py --changed-only --advisory --json-out docs\audit\tmp\quality-gate-evidence-advisory.json
```

### 2. Criar os scripts ausentes em frentes separadas

- `check_evidence_run_consistency.py`
- `check_evidence_reference_policy.py`
- `check_evidence_redirect_registry.py`
- `check_documentation_status_consistency.py`
- `run-profile.ps1`

Cada um como frente separada com evidence própria.

### 3. Corrigir runs antigas problemáticas (opcional, por frente separada)

As runs `20260531-2117-firmware-approval-review-physical` e `20260531-2137-firmware-approval-review-physical` estão sem `manifest.json`. Por política de imutabilidade de evidência, não devem ser alteradas retroativamente — mas podem ser documentadas em uma nota de reconciliação.

### 4. Promoção para blocking

Após 5+ execuções em advisory sem falsos positivos confirmados, avaliar promoção do gate para `blocking: true` em `gate-registry.yaml` e inclusão em `documentation-core`.

---

## Non-claims desta frente

- Não alterado código de produto
- Não executada validação física
- Não executada validação de runtime
- Não registrado como blocker
- Não adicionado ao documentation-core como blocker
- Não usado `git add .`
- Não declarado PR, commit ou merge
