# Risk Analysis

## Riscos desta frente

### R1 — Falso positivo do checker (BAIXO)

O checker pode classificar incorretamente texto em `validation-results.md` como um claim de runtime/hardware quando o texto é apenas descritivo ou negativo.

**Mitigação**: O checker usa regex específicos. Em modo advisory, falsos positivos não bloqueiam. Serão corrigidos ao longo das execuções.

---

### R2 — Falso negativo do checker (MÉDIO)

Um agente criativo pode estruturar `commands.md` de forma não padrão para evitar a detecção de "Recommended" sections.

**Mitigação**: O checker verifica múltiplos padrões de heading. Regra 6 (manifest vs evidence conflict) provê checagem ortogonal. Melhoria contínua esperada.

---

### R3 — Runs legadas sem manifest.json (BAIXO)

O checker detectará runs antigas sem `manifest.json` como BLOCKER. Em modo advisory, isso não bloqueia, mas gera ruído no relatório.

**Mitigação**: Já documentado. Runs físicas de 20260531 sem manifest foram detectadas. São runs legítimas sem schema — classificadas como WARNING/BLOCKER advisory.

---

### R4 — Scripts de validação ausentes (MÉDIO)

`check_evidence_run_consistency.py`, `check_evidence_reference_policy.py`, `check_evidence_redirect_registry.py`, `check_documentation_status_consistency.py` e `run-profile.ps1` não existem no repositório.

**Mitigação**: Documentado como NOT_EXECUTED: SCRIPT_NOT_FOUND. Esses scripts devem ser criados em frentes separadas quando necessário.

---

### R5 — Escopo crescente para blocking (BAIXO-MÉDIO)

O gate está em modo advisory agora. Se promovido a blocking sem análise de falsos positivos, pode bloquear runs legítimas.

**Mitigação**: Critério de promoção documentado em `gate-registry.yaml`: mínimo 5 runs reais sem falso positivo antes de blocking.

---

## Riscos remanescentes

- O checker não verifica autenticidade de exit codes — um agente pode fabricar "exit_code=0" sem executar o comando.
- Sem integração CI real, o checker só roda quando invocado manualmente ou via governance script.
- O `--changed-only` depende do `git status --porcelain` — apenas detecta runs modificadas, não todas as runs históricas.
