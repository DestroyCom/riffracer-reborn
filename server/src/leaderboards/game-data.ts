/**
 * Game constants used by player profiles. Text facts and colour values only, taken from
 * the game's `vehicleSelect`, `paint_PC` and `driverLevel_PC` tables: no game file is
 * read at runtime and no game asset is shipped.
 */

export interface Paint {
  name: string;
  /** Three body colours, `#RRGGBB`. */
  colors: [string, string, string];
}

export interface Car {
  /** Code used in ghosts (`ghost_v18.car`). */
  code: string;
  name: string;
  /** Paints in `ghost_v18.pack` order. */
  paints: Paint[];
}

const p = (name: string, a: string, b: string, c: string): Paint => ({ name, colors: [a, b, c] });

/** Cars in `Profile_Steam.FavouriteCar` order. Goliath (`dod`) is not counted by the game and is left out. */
export const CARS: readonly Car[] = [
  { code: "alf", name: "Pulse", paints: [
    p("Arctic", "#2B326C", "#2B7FA6", "#3EC7F1"),
    p("Miami", "#AF00AF", "#AA00AA", "#A500A5"),
    p("Shadow", "#323232", "#282828", "#232320"),
    p("Ice", "#B4B4B4", "#AAAAAA", "#A0A0A0"),
    p("Forest", "#006400", "#005A00", "#005500"),
    p("Rosso", "#FF2800", "#B50F1D", "#BE3607"),
    p("Carmine", "#9C0D19", "#B50F1D", "#BE3607"),
    p("Glacier", "#6ABBE1", "#D1E6F0", "#FFFFFF"),
    p("Cobalt", "#003366", "#003264", "#002D5A"),
  ] },
  { code: "bui", name: "Rocket", paints: [
    p("Brink", "#420027", "#FF7000", "#FF3FB1"),
    p("Cirrus", "#007B5D", "#5AE1C0", "#00FFE1"),
    p("Mono", "#323232", "#282828", "#232320"),
    p("Alpine", "#006400", "#005A00", "#005000"),
    p("Candyflip", "#FF2800", "#C83232", "#FF3232"),
    p("Magenta", "#FF00FF", "#643264", "#963296"),
    p("Drophead", "#40E0D0", "#36DCC8", "#36D2C3"),
    p("Hotline", "#FF00FF", "#0000FF", "#000000"),
  ] },
  { code: "cor", name: "Inferno", paints: [
    p("Zinc", "#690E0C", "#490200", "#6BAEDE"),
    p("Mint Ice", "#87FFEB", "#73EBD7", "#64FFC8"),
    p("Rosso", "#FF2800", "#F52800", "#EB2800"),
    p("Lemonade", "#FFFF00", "#C8C828", "#FFFF50"),
    p("Apple", "#00FF00", "#28C828", "#50FF50"),
    p("Studio", "#000000", "#646464", "#000000"),
    p("Treviso", "#647279", "#A4ADB6", "#E1F4FF"),
    p("Data", "#070808", "#1D1F20", "#2B2F31"),
  ] },
  { code: "rs1", name: "Comet", paints: [
    p("Tangiers", "#990500", "#FD4C00", "#9F4800"),
    p("Cameo", "#F02800", "#C80000", "#BE0000"),
    p("Lemonade", "#FFA500", "#C8A500", "#F0A500"),
    p("Apple", "#009600", "#288C28", "#508250"),
    p("Bubblegum", "#781464", "#5A005A", "#500050"),
    p("Turbo", "#69BCE4", "#CDFFFF", "#FFFFFF"),
    p("Splash", "#006EFF", "#00FFD3", "#00FF85"),
  ] },
  { code: "vau", name: "Razor", paints: [
    p("Cobalt", "#490500", "#FF003F", "#00B9FF"),
    p("Rosso", "#EB0000", "#C80000", "#E10000"),
    p("Sour", "#FFA500", "#C8A500", "#F0A500"),
    p("Apple", "#00AA00", "#00A000", "#009600"),
    p("Target", "#282A2D", "#A9BADD", "#DCE8FF"),
    p("Crystal", "#A8FFF6", "#A5E3FF", "#FFFFFF"),
    p("Midnight", "#000000", "#050505", "#0A0A0A"),
    p("Shade", "#000000", "#000000", "#339FFF"),
    p("Hotline", "#FF00FF", "#0000FF", "#000000"),
  ] },
  { code: "fab", name: "Photon", paints: [
    p("Haze", "#0092CF", "#CF1400", "#CF3200"),
    p("Olympos", "#00173D", "#528BB6", "#69FFCB"),
    p("Rosso", "#FF2800", "#E62800", "#CD2800"),
    p("Lemonade", "#FFD700", "#FAD200", "#F5CD00"),
    p("Forest", "#008000", "#007800", "#006E00"),
    p("Hotline", "#8000FF", "#7800FA", "#6E00F0"),
    p("Ultra", "#323232", "#2D2D2D", "#1E1E1E"),
    p("Carbon", "#000000", "#000000", "#646464"),
    p("Mach", "#473A96", "#3A963B", "#6F3A96"),
  ] },
  { code: "hon", name: "Bolt", paints: [
    p("Mojito", "#F0FF2D", "#5BFF2D", "#88FFD3"),
    p("Deep Sky", "#234C73", "#0088FF", "#00E3FF"),
    p("Rosso", "#FF2800", "#C80000", "#B40000"),
    p("Apple", "#009600", "#288C28", "#508250"),
    p("Midnight", "#000000", "#323232", "#323232"),
    p("Citronic", "#FFA500", "#C8A500", "#F0A500"),
    p("Powder", "#234C73", "#0088FF", "#00E3FF"),
    p("Downtown", "#000000", "#000863", "#BD7154"),
    p("Hotline", "#FF00FF", "#0000FF", "#000000"),
  ] },
  { code: "cad", name: "Havana", paints: [
    p("Cherry", "#5D0719", "#9A000D", "#FF005D"),
    p("Bluenote", "#3F48CC", "#333EC1", "#333EBD"),
    p("Butter", "#FFD700", "#FAD200", "#F5CD00"),
    p("Cameo", "#FF2800", "#9A050D", "#FF0A28"),
    p("Smartie", "#FFFF00", "#FF7F27", "#FF7F32"),
    p("Apple", "#008C00", "#008200", "#007800"),
    p("Royale", "#781464", "#5A005A", "#500050"),
    p("Midnight", "#000000", "#191919", "#000000"),
    p("Bird", "#0059FF", "#00C3FF", "#5A99FF"),
  ] },
  { code: "rol", name: "Ghost", paints: [
    p("Tahiti", "#007326", "#0800F6", "#00F661"),
    p("Blackout", "#000000", "#0A0A0A", "#141414"),
    p("Apple", "#00A000", "#289628", "#508C50"),
    p("Sour", "#FFA500", "#C8A500", "#F0A500"),
    p("Pharaoh", "#43485A", "#484680", "#AA9EF5"),
    p("Blade", "#002337", "#00496B", "#5B718E"),
    p("Hotline", "#FF00FF", "#0000FF", "#000000"),
  ] },
  { code: "mer", name: "Blaze", paints: [
    p("Blackout", "#050505", "#141414", "#1E1E1E"),
    p("Oxide", "#01131E", "#005E9C", "#009C82"),
    p("Gunmetal", "#141414", "#646464", "#191919"),
    p("Rosso", "#FF2800", "#F01E00", "#EB1E00"),
    p("Candy", "#00AF00", "#00AA00", "#00A000"),
    p("Dusk", "#002363", "#005B6D", "#001C2F"),
    p("Powder", "#5F9EA0", "#5A9696", "#55918C"),
  ] },
  { code: "mot", name: "Harrington", paints: [
    p("Iceberg", "#D8874F", "#4F79D8", "#5DA2FF"),
    p("Midnight", "#050505", "#0A0A0A", "#191934"),
    p("Scirocco", "#234C73", "#0088FF", "#00E3FF"),
    p("Cameo", "#FF2800", "#C80000", "#FF0000"),
    p("Lemonade", "#FFFF00", "#C8C828", "#FFFF50"),
    p("Apple", "#00FF00", "#28C828", "#50FF50"),
    p("Pepper", "#6D1B0D", "#982612", "#FF401E"),
    p("Lightning", "#162A54", "#0051F6", "#DD00F6"),
    p("Hotline", "#FF00FF", "#0000FF", "#000000"),
  ] },
  { code: "pha", name: "Deauville", paints: [
    p("Rosso", "#350300", "#FF3645", "#FF2D00"),
    p("Forest", "#05280A", "#0F8220", "#14AC2B"),
    p("Gunmetal", "#191919", "#141414", "#0F0F0F"),
    p("Blush", "#FF80C0", "#EB6CAC", "#F576B6"),
    p("Scirocco", "#2800FF", "#008009", "#00E4FF"),
    p("Cameo", "#C82800", "#BE1E00", "#B41400"),
    p("Royale", "#FFA500", "#C8A500", "#F0A500"),
    p("Waffle", "#009600", "#009100", "#008700"),
  ] },
  { code: "che", name: "Scrugg", paints: [
    p("Iceberg", "#87CEFA", "#6EA0D2", "#6496C8"),
    p("Sour", "#FFD700", "#FAD200", "#F5CD00"),
    p("Candy", "#FF2800", "#C82800", "#FF2800"),
    p("Neon", "#00FF00", "#28C828", "#50FF50"),
    p("Cameo", "#781464", "#5A005A", "#500050"),
    p("Sunset", "#FE980E", "#F88E01", "#F38C01"),
    p("Crossroads", "#000000", "#0A0A0A", "#191934"),
    p("Jeepney", "#FFFFFF", "#DCDCDC", "#D2D2D2"),
    p("Hotline", "#FF00FF", "#0000FF", "#000000"),
  ] },
  { code: "f1r", name: "Monaco", paints: [
    p("Default", "#330000", "#FF0000", "#FF3A00"),
  ] },
  { code: "pl1", name: "Police", paints: [
    p("Default", "#F0F0F0", "#FFFFFF", "#FFFFFF"),
  ] },
];

const isIndex = (v: unknown, length: number): v is number => typeof v === "number" && Number.isInteger(v) && v >= 0 && v < length;

export function carByIndex(index: unknown): Car | undefined {
  return isIndex(index, CARS.length) ? CARS[index] : undefined;
}

export function carByCode(code: unknown): Car | undefined {
  return typeof code === "string" ? CARS.find((c) => c.code === code) : undefined;
}

export function paintOf(car: Car, pack: unknown): Paint | undefined {
  return isIndex(pack, car.paints.length) ? car.paints[pack] : undefined;
}

/** Total XP needed to reach each driver level (index = level, 0 to 40). */
export const LEVEL_XP: readonly number[] = [
  0,
  ...Array.from({ length: 20 }, (_, i) => (i + 1) * 500_000),
  11e6, 12e6, 13e6, 14e6, 15e6, 17.5e6, 20e6, 22.5e6, 25e6, 27.5e6,
  30e6, 40e6, 50e6, 75e6, 100e6, 125e6, 250e6, 500e6, 750e6, 1000e6,
];

export const MAX_LEVEL = LEVEL_XP.length - 1;

export interface LevelInfo {
  level: number;
  /** Progress to the next level, 0 to 1 (1 at the maximum level). */
  progress: number;
  /** XP left to the next level; null at the maximum level. */
  xpToNext: number | null;
  max: boolean;
}

/** `Profile_Steam.DriverLevel`: integer part = level, decimals = progress to the next level. */
export function levelInfo(driverLevel: unknown): LevelInfo | undefined {
  if (typeof driverLevel !== "number" || !Number.isFinite(driverLevel) || driverLevel < 0) return undefined;
  if (driverLevel >= MAX_LEVEL) return { level: MAX_LEVEL, progress: 1, xpToNext: null, max: true };
  const level = Math.floor(driverLevel);
  const progress = driverLevel - level;
  return {
    level,
    progress,
    xpToNext: Math.round((1 - progress) * (LEVEL_XP[level + 1] - LEVEL_XP[level])),
    max: false,
  };
}
