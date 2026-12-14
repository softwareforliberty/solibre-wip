#include "repair.h"

namespace solibre::config {

Repair Decide(const EntryFacts &facts, const EntryRule &rule, Owner owner,
              bool reserved_app_folder) {
  if (facts.kind == EntryKind::kNone) {
    return Repair::kCreate;
  }
  if (facts.kind != rule.kind) {
    return Repair::kMoveAsideThenCreate;
  }
  if (facts.uid != owner.uid || facts.gid != owner.gid) {
    return reserved_app_folder ? Repair::kLeave : Repair::kReplaceByCopy;
  }
  return facts.mode == rule.mode ? Repair::kNone : Repair::kChmod;
}

Repair AfterFailedCopy(Repair repair) {
  return repair == Repair::kReplaceByCopy ? Repair::kMoveAsideThenCreate
                                          : repair;
}

}  // namespace solibre::config
