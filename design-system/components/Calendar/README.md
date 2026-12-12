Calendrier (react-day-picker 9).

**Quand l'utiliser** : Défis datés, filtre d'historique de courses.

**Ce que fournit le consommateur** : Props de `DayPicker` : `mode`, `selected`, `onSelect`, `defaultMonth`.

Source : shadcn/ui, `components/ui/calendar.tsx` (repris tel quel du bundle StroyBot). Utilisation : `window.RiffRacer.Calendar`.

> ⚠ Hérite du défaut StroyBot : syntaxe Tailwind v3 `w-[--cell-size]` → cellules écrasées en Tailwind v4. Corriger en `w-(--cell-size)` dans le projet.
