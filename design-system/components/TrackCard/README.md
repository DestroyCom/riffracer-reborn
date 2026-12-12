Song card: cover, title, artist, metadata and a « Lancer la course » (start the race) action.

**When to use it**: library, selection before a race. Follows the anatomy of StroyGetter's result card (thumbnail on the left, details on the right, action at the bottom right).

**What the consumer provides**: cover (square, `radius-md`; fallback: `secondary` square + lucide `music` icon), title (`title`, 2 lines max), artist (italic `caption`, like StroyGetter's metadata), badges (BPM, duration, difficulty), personal record in `tabular-nums`.

**States**: default `border`; hover `accent`; **selected** `primary` border + `glow-magenta` (one song at a time); analysing: Progress instead of the badges.

Hand-built pattern (not an export of the bundle), made of Card, Badge, Button.
