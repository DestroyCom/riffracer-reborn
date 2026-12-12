Modal window.

**When to use it**: Pause, confirming that a race is abandoned, deleting a song.

**What the consumer provides**: `Dialog open/onOpenChange` > `DialogTrigger asChild` + `DialogContent` (`DialogHeader` > `DialogTitle` + `DialogDescription`, `DialogFooter`).

Source: shadcn/ui, `components/ui/dialog.tsx` (taken as is from the StroyBot bundle). Usage: `window.RiffRacer.Dialog`.

> The preview opens it with `modal={false}` so that it stays readable inside the card.
