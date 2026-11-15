# Verification and GitHub Actions usage

Version branches are pushed once; their push checks are visible in the PR.
The workflow does not repeat the same complete build on pull_request.
It keeps push and workflow_dispatch triggers. Fork-only PRs without a branch
push in this repository do not automatically run this workflow.

## Selected modes

| Request | GitHub verification | Git publication |
| --- | --- | --- |
| Development push, publish=false and verify=false/absent | Settings/version metadata only | None |
| Push with verify=true, publish=false | Complete guest/host/Vita checks | None |
| Milestone push with publish=true | Complete guest/host/Vita checks | Only on the declared candidate branch |
| workflow_dispatch | Complete guest/host/Vita checks | None |

The optional verify flag allows an explicit full remote verification without
publishing another VPK. A development settings-only result establishes valid
candidate metadata. Complete runtime evidence for that development version
comes from local regression reports, not the settings job.

## Local development

Run tools/ci_checks.py in Release and Debug ASan/UBSan with the compiled
guest and pinned SDK ELF configured. Run tools/qualify_ps2sdk.py for full
independent SDK lifecycle, memory, VRAM and viewport qualification. Retain
results in the version validation report and PR. Local work can continue
while hosted runner usage is unavailable.

## Milestone gates

Enabling publish always enables full verification, even if verify=false.
Guest compilation/reproducibility, both complete host profiles and Vita
packaging retain their existing steps, permissions, dependencies and gates.
The publisher requires their success, at least 119 tests, mandatory native
records, SDK/VRAM agreement, package checks and the exact branch-head lease.
It still commits the actual VPK through ordinary Git only after a matching
push. Manual verification does not publish packages.

The mode selection saves future hosted runner usage; it does not change the
account plan, billing settings, spending budgets or available quota. No
provider-blocked run is considered a successful build. The accepted Vita
package remains the device reference until a verified milestone is published.
