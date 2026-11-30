/**
 * Réponses "Parse" attendues par Riff Racer.
 * Reprises à l'identique de riffapi-local (rebane2001) : c'est le minimum
 * qui permet au jeu de se croire en ligne et de débloquer la conversion de pistes.
 */

import type { ParseConfig } from "../config.js";

const FIXED_DATE = "2000-01-01T00:00:00.000Z";
const NEWS_LANGS = ["en", "fr", "de", "es", "it", "ru"] as const;

export function buildClassResponses(cfg: ParseConfig): Record<string, unknown> {
  const news: Record<string, unknown> = {
    objectId: "RiffRacerRebornNews",
    createdAt: FIXED_DATE,
    updatedAt: FIXED_DATE,
    Status: "Active",
    Pinned: true,
    ID: 16,
  };
  for (const lang of NEWS_LANGS) {
    news[lang] = cfg.newsMessage;
    news[`${lang}Title`] = cfg.newsTitle;
  }

  return {
    Configuration: {
      results: [
        {
          objectId: "ITz5K79wcQ",
          createdAt: "2015-08-27T16:48:23.993Z",
          updatedAt: "2015-10-06T15:37:10.761Z",
          RegionGroup: "Default",
          OnTrackCoinValue: 10,
          TrackConversionCost: cfg.trackConversionCost,
          ShareScoreCoinReward: 200,
          WatchAdCoinReward: 200,
          TrackCreatorCoinReward: 100,
        },
      ],
    },
    News: { results: [news] },
    Profile_Steam: {
      results: [
        {
          objectId: `${cfg.username}Profile`,
          SystemID: "1",
          FavouriteCar: 1,
          FavouriteSong: "null",
          FavouriteGenre: "pop",
          DriverLevel: 0,
          Platform: "PC",
          Username: cfg.username,
          createdAt: FIXED_DATE,
          updatedAt: FIXED_DATE,
        },
      ],
    },
    Version: {
      results: [
        {
          objectId: "BoJMZ1TQJZ",
          createdAt: "2015-02-10T20:50:24.164Z",
          updatedAt: "2015-02-10T21:05:53.214Z",
          Ver: 100,
        },
      ],
    },
    _Installation: { opens: 1, updatedAt: FIXED_DATE },
  };
}

export const EMPTY_RESULTS = { results: [] };

export function randomObjectId(): string {
  const letters = "abcdefghijklmnopqrstuvwxyz";
  let id = "";
  for (let i = 0; i < 10; i++) id += letters[Math.floor(Math.random() * letters.length)];
  return id;
}
