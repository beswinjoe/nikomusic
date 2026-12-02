import { ChevronRight } from 'lucide-react';
import { useState } from 'react';
import { PrefetchLink } from '@/components/PrefetchLink';
import { shelfHeader, shelfList, shelfSection } from '@/components/shelf';
import { PlayIcon } from '@/components/icons/Transport';
import type { MusicItem } from '@/data/music/types';
import { fetchBrowse, fetchPlaylist, fetchSearch } from '@/data/music/api';
import {
  CORE_MOODS,
  MOOD_CATEGORIES_BROWSE_ID,
  rankTracks,
  moodSourceLanguages,
  matchesMoodLanguage,
  selectMoodPlaylists,
  type MoodDefinition,
  type ScoredCandidate,
} from '@/data/music/recommendations';
import { getTasteProfile, recordMoodPick } from '@/data/music/tasteProfile';
import { usePlayer } from '@/state/player';

let moodRequest = 0;
const moodQueueCache = new Map<string, { candidates: ScoredCandidate[]; fetchedAt: number; languages: string }>();
const MOOD_CACHE_MS = 10 * 60_000;

/**
 * Generates and starts a personalized, anti-repetitive queue for [mood].
 * Blends mood playlists with listener favorites while excluding contradictory or skipped tracks.
 */
export async function playMoodStation(mood: MoodDefinition): Promise<'empty' | void> {
  const request = ++moodRequest;
  const profile = getTasteProfile();
  const seed = Date.now();
  const recentOpeners = profile.moodOpeners[mood.id] ?? [];

  let candidates: ScoredCandidate[] = [];
  const languages = moodSourceLanguages(profile, seed);
  const preferred = languages.split(',');
  const sourceMatches = (item: MusicItem) =>
    matchesMoodLanguage(item.title, item.title + ' ' + item.subtitle, preferred, true);
  const cached = moodQueueCache.get(mood.id);
  if (cached && cached.languages === languages && seed - cached.fetchedAt < MOOD_CACHE_MS && cached.candidates.length >= 16) {
    candidates = [...cached.candidates];
  } else {
    try {
      const page = await fetchBrowse({ browseId: MOOD_CATEGORIES_BROWSE_ID, params: mood.params });
      const selected = selectMoodPlaylists({ ...page, grid: page.grid.filter(sourceMatches), shelves: page.shelves.map(s => ({ ...s, items: s.items.filter(sourceMatches) })) }, mood, profile, 4, seed);
      const loaded = await Promise.all(
        selected.map(async ({ item, shelfTitle }) => {
          try {
            const { page: playlist } = await fetchPlaylist(item.id);
            return playlist.tracks.map((track) => ({
              track,
              sourcePlaylistTitle: item.title,
              sourcePlaylistSubtitle: `${shelfTitle} ${item.subtitle}`,
            }));
          } catch {
            return [];
          }
        }),
      );
      candidates = loaded.flat();
    } catch {
      candidates = [];
    }

    // Fallback search when YTM category shelves return too few tracks
    if (candidates.length < 15) {
      for (const query of [mood.title + ' songs playlist', ...mood.fallbackQueries].flatMap(q => preferred.map(lang => lang + ' ' + q))) {
        try {
          const searchRes = await fetchSearch(query);
          const playlistHit = searchRes.playlists.find((p: MusicItem) => p.kind === 'playlist' && sourceMatches(p));
          if (playlistHit) {
            const { page: playlist } = await fetchPlaylist(playlistHit.id);
            candidates.push(
              ...playlist.tracks.map((track) => ({
                track,
                sourcePlaylistTitle: playlistHit.title,
                sourcePlaylistSubtitle: playlistHit.subtitle,
              })),
            );
          }
          if (candidates.length >= 25) break;
        } catch {
          // Continue to next query
        }
      }
    }

    if (candidates.length) {
      moodQueueCache.set(mood.id, { candidates: [...candidates], fetchedAt: seed, languages });
    }
  }

  const ranked = rankTracks(candidates.filter(c => matchesMoodLanguage(c.track.title, c.track.album?.name ?? '', preferred, false)), profile, {
    mode: 'mood',
    mood,
    recentOpeners,
    nowMs: seed,
    limit: 50,
    seed,
  });

  if (request !== moodRequest) return;
  if (!ranked.length) return 'empty';
  recordMoodPick(
    mood.id,
    ranked.slice(0, 5).map((t) => t.videoId),
  );
  usePlayer.getState().playTracks(ranked, 0, {
    title: `${mood.title} Mix`,
    type: 'home',
    id: `mood:${mood.id}`,
  });
}

import { MoodVectorArt } from './MoodArtwork';

export function MoodCard({ mood }: { mood: MoodDefinition }) {
  const [loading, setLoading] = useState(false);
  const [empty, setEmpty] = useState(false);

  const handleClick = async () => {
    if (loading) return;
    setLoading(true);
    setEmpty(false);
    try {
      setEmpty(await playMoodStation(mood) === 'empty');
    } finally {
      setLoading(false);
    }
  };

  return (
    <div className="flex min-w-0 flex-col">
      <div className="group/card relative rounded-artwork-md">
        <MoodVectorArt moodId={mood.id} />
        <button
          type="button"
          onClick={() => void handleClick()}
          aria-busy={loading}
          aria-label={`Play ${mood.title} Mix`}
          className="absolute inset-0 z-1 rounded-[inherit]"
        />
        <div className="pointer-events-none absolute inset-0 z-2 rounded-[inherit] bg-lockup-hover opacity-0 transition-opacity duration-100 ease-in group-hover/card:opacity-100 group-focus-visible/card:opacity-100">
          <span className="absolute bottom-2.5 left-2.5 grid size-[30px] place-items-center rounded-full bg-thin-material text-white [backdrop-filter:saturate(180%)_blur(60px)]">
            <PlayIcon size={16} />
          </span>
        </div>
      </div>
      <div className="mt-2 flex min-w-0 flex-col gap-px">
        <button
          type="button"
          onClick={() => void handleClick()}
          className="truncate text-left type-callout text-primary hover:underline"
        >
          {mood.title}
        </button>
        <span className="truncate type-callout text-secondary">{empty ? 'No matching tracks. Try again.' : mood.tagline}</span>
      </div>
    </div>
  );
}

/**
 * Find Your Mood shelf for Home: 10 curated mood stations matching Niko's Liquid Glass visual language.
 */
export function MoodShelf() {
  return (
    <section className={shelfSection}>
      <h2 className={shelfHeader}>
        <PrefetchLink to="/moods" className="inline-flex items-center gap-0.5 hover:underline">
          <span>Find Your Mood</span>
          <ChevronRight size={17} strokeWidth={2.4} className="text-secondary" aria-hidden="true" />
        </PrefetchLink>
      </h2>
      <ul className={`${shelfList} [--rows:1] [--row-gap:24px] [--xs-width:144px] [--cols-s:4] [--cols-m:5] [--cols-l:6] [--cols-xl:6]`}>
        {CORE_MOODS.map((mood) => (
          <li key={mood.id}>
            <MoodCard mood={mood} />
          </li>
        ))}
      </ul>
    </section>
  );
}
