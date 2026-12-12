Fenêtre modale.

**Quand l'utiliser** : Pause, confirmation d'abandon, suppression d'un morceau.

**Ce que fournit le consommateur** : `Dialog open/onOpenChange` > `DialogTrigger asChild` + `DialogContent` (`DialogHeader` > `DialogTitle` + `DialogDescription`, `DialogFooter`).

Source : shadcn/ui, `components/ui/dialog.tsx` (repris tel quel du bundle StroyBot). Utilisation : `window.RiffRacer.Dialog`.

> La preview l'ouvre en `modal={false}` pour rester lisible dans la carte.
