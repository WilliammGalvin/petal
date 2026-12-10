# Showcase demos

Three small simulated CLIs, each generated from an `.orchard` spec with a
deliberately different visual style. The generated headers are checked in
next to their specs, so the demos build without the codegen tooling:

| Demo | Spec | Style | Try |
| --- | --- | --- | --- |
| `forge_demo` | `forge.cli.orchard` / `forge.cli.hpp` | Dark theme, heavy borders, dense tables, live steps + progress bar | `forge_demo status`, `forge_demo deploy web@staging` |
| `bloom_demo` | `bloom.cli.orchard` / `bloom.cli.hpp` | Light theme, rounded boxes, banner, friendly prompts | `bloom_demo today`, `bloom_demo beds water` |
| `ark_demo` | `ark.cli.orchard` / `ark.cli.hpp` | High-contrast theme, ascii borders + spinner, banner | `ark_demo backup -i`, `ark_demo list` |

Regenerate a header after editing its spec:

```sh
petal gen examples/forge.cli.orchard -o examples/forge.cli.hpp
petal gen examples/bloom.cli.orchard -o examples/bloom.cli.hpp
petal gen examples/ark.cli.orchard   -o examples/ark.cli.hpp
```

Screenshots below were captured with `FORCE_COLOR=3 COLUMNS=88` (prompt
demos fed on stdin; everything is simulated data).

## forge — deployments (dark / heavy)

![forge_demo status](screenshots/forge-status.png)

![forge_demo deploy](screenshots/forge-deploy.png)

![forge_demo rollback](screenshots/forge-rollback.png)

## bloom — garden planner (light / rounded)

![bloom_demo today](screenshots/bloom-today.png)

![bloom_demo add](screenshots/bloom-add.png)

![bloom_demo beds water](screenshots/bloom-water.png)

## ark — backups (high-contrast / ascii)

![ark_demo backup](screenshots/ark-backup.png)

![ark_demo list](screenshots/ark-list.png)

![ark_demo restore](screenshots/ark-restore.png)
