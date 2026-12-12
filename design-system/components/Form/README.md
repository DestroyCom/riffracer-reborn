Liaison react-hook-form : label, contrôle, description et erreur reliés.

**Quand l'utiliser** : Tous les formulaires (profil, import par URL).

**Ce que fournit le consommateur** : `Form {...useForm()}` > `FormField control name render` > `FormItem` > `FormLabel` + `FormControl` + `FormDescription` + `FormMessage`. `useForm` est réexporté par le bundle.

Source : shadcn/ui, `components/ui/form.tsx` (repris tel quel du bundle StroyBot). Utilisation : `window.RiffRacer.Form`.
