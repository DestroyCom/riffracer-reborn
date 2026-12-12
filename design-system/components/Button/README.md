shadcn/ui action button.

**When to use it**: Any action; a single `default` (primary) per screen, which is the one that may carry `glow-magenta`.

**What the consumer provides**: `variant`: default · secondary · outline · ghost · destructive · link; `size`: default (h-9) · sm (h-8) · lg (h-10) · icon (size-9); `asChild` to wrap a link.

Source: shadcn/ui, `components/ui/button.tsx` (taken as is from the StroyBot bundle). Usage: `window.RiffRacer.Button`.

> The bundle inherits the `twitch` and `discord` variants from StroyBot: they have no colour here (tokens removed), do not use them. For the halo of the main call to action: `style={{boxShadow:'var(--glow-magenta)'}}`.
