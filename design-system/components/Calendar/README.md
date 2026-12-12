Calendar (react-day-picker 9).

**When to use it**: Dated challenges, race history filter.

**What the consumer provides**: `DayPicker` props: `mode`, `selected`, `onSelect`, `defaultMonth`.

Source: shadcn/ui, `components/ui/calendar.tsx` (taken as is from the StroyBot bundle). Usage: `window.RiffRacer.Calendar`.

> ⚠ Inherits a StroyBot defect: Tailwind v3 syntax `w-[--cell-size]` → squashed cells in Tailwind v4. Fix it as `w-(--cell-size)` in the project.
