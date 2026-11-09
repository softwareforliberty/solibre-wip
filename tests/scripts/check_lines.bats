# Covers: test-scaffolding Q3

@test "the gate names neither kcov nor mull" {
  run grep -nE 'kcov|mull' scripts/check
  [[ "${status}" -eq 1 ]]
}

@test "the audit never names the init's sources" {
  run grep -n 'src/org.solibre.init' scripts/audit
  [[ "${status}" -eq 1 ]]
}
