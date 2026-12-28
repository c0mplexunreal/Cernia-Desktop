# Cernia-Windows Design Sync

Source files inspected read-only from `C:\Users\c0mplex\Documents\Cernia (new version)`:
- `design-system/cernia/MASTER.md`
- `web-ui/src/index.css` (`:root` / `html[data-theme="dark"]` CSS variables; Tailwind v4 repo uses CSS custom properties without `@theme`)
- `web-ui/index.html`
- `web-ui/src/components/BrandLogo.tsx`
- `web-ui/public/logo.svg`

## Color Token Mapping (Dark Cryo)

| Cernia Web (`index.css`) | Web Value | `qml/theme/Theme.qml` | Desktop Usage |
|---|---|---|---|
| `--c-bg` | `#070d17` | `bgCanvas` | Root window background |
| `--c-topbar` | `#070d17` | `bgTopBar` | Top Bar (`44px`) |
| `--c-surface` | `#0c1524` | `bgSurface` | Media Bin, Inspector, Transport Bar and Timeline dock |
| `--c-surface-2` | `#111e33` | `bgRecessed` | Dropzone, secondary buttons and cards |
| `--c-popover` | `#09101d` | `bgPopover` | Preview stage backdrop |
| `StatusCard.tsx` `bg-[#050a14]` | `#050a14` | `bgStageFrame` | Aspect-ratio preview frame |
| `--c-surface-hover` | `#162742` | `bgSurfaceHover` | Interactive hover surface |
| `--c-border` | `rgba(148,197,255,0.14)` | `borderSubtle` (`#2494c5ff`) | `1px` panel dividers and borders |
| `--c-border-strong` | `rgba(125,211,252,0.34)` | `borderStrong` (`#577dd3fc`) | Dropzone border, logo frame and hover border |
| `--c-text` | `#f1f5f9` | `textPrimary` | Primary text and metadata values |
| `--c-text-2` | `#cbd5e1` | `textSecondary` | Secondary button labels |
| `--c-muted` | `#7f97b5` | `textMuted` | Labels, placeholders and empty states |
| `--c-accent` | `#38bdf8` | `accent` | Focus ring and drop highlight |
| `--c-accent-soft` | `rgba(56,189,248,0.13)` | `accentSoft` (`#2138bdf8`) | Active drop overlay |
| `--c-accent-border` | `rgba(56,189,248,0.42)` | `accentBorder` (`#6b38bdf8`) | Active overlay border |
| `--c-accent-text` | `#7dd3fc` | `accentText` | Section headers and accent labels |
| `--c-primary` | `#2563eb` | `primary` | Primary CTA (`Open Video`) |
| `--c-primary-hover` | `#1d4ed8` | `primaryHover` | Primary CTA hover |
| `--c-primary-text` | `#ffffff` | `primaryText` | Primary CTA foreground |
| `--c-ok` / soft / border / text | `#10b981` / `12%` / `36%` / `#6ee7b7` | `ok`, `okSoft`, `okBorder`, `okText` | `NVENC` ready badge |
| `--c-warn` / soft / border / text | `#f59e0b` / `12%` / `36%` / `#fcd34d` | `warn`, `warnSoft`, `warnBorder`, `warnText` | `CPU` fallback badge |
| `--c-danger` / soft / border / text | `#f43f5e` / `12%` / `38%` / `#fda4af` | `danger`, `dangerSoft`, `dangerBorder`, `dangerText` | Media probe errors |
| `--c-scroll-thumb` / hover | `rgba(148,197,255,0.28)` / `rgba(56,189,248,0.55)` | `scrollThumb`, `scrollThumbHover` | Thin scrollbar (`6px`) |

## Desktop-Only Tokens (`// TODO: sync token from Cernia Web`)

- `bgSurfacePressed` (`#1c3152`)
- `bgDisabled` (`#0e192b`)
- `textDisabled` (`#526580`)
- `primaryPressed` (`#1e40af`)
- `timelineRulerBg` (`#0a1220`)
- `playheadColor` (`#38bdf8`)

## Typography and Motion Notes

- Web fonts (`Space Grotesk`, `IBM Plex Sans`, `JetBrains Mono`) are declared first with native Windows fallbacks (`Segoe UI Variable`, `Segoe UI`, `Cascadia Mono`, `Consolas`).
- Flat layering only: `1px` hairline borders and surface shade steps. No blur, glow, animated gradients or bounce animations.
- Hover and pressed color transitions stay within `80-110 ms`.
- Brand mark geometry is copied verbatim into `resources/icons/cernia_logo.svg` with Dark Cryo fill `#f1f5f9`.

## Phase 7.5 Theme Update (Carbon Monochrome)

Bảng màu Desktop đã chuyển sang Đen Xám đơn sắc (`#09090b` -> `#121215` -> `#1a1a1e`). Primary dùng `#f4f4f5` với chữ `#09090b`. Motion duration `90-170 ms` dùng `Easing.OutCubic`.
