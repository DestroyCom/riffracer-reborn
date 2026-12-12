react-hook-form binding: label, control, description and error linked together.

**When to use it**: Every form (profile, import from a URL).

**What the consumer provides**: `Form {...useForm()}` > `FormField control name render` > `FormItem` > `FormLabel` + `FormControl` + `FormDescription` + `FormMessage`. `useForm` is re-exported by the bundle.

Source: shadcn/ui, `components/ui/form.tsx` (taken as is from the StroyBot bundle). Usage: `window.RiffRacer.Form`.
