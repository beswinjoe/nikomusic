// @vitest-environment happy-dom
import { act, createElement } from 'react';
import { createRoot } from 'react-dom/client';
import { expect, it, vi } from 'vitest';
import { getAudio, getMixBeat, getPlayhead } from '@/state/player';
import { useScrubber } from './useScrubber';

vi.mock('@/state/player', () => ({
  getAudio: vi.fn(),
  getMixBeat: vi.fn(),
  getPlayhead: vi.fn(),
  usePlayer: (select: (state: object) => unknown) => select({ status: 'playing' }),
}));

it('keeps one animation frame across seeks and motion preference changes, and releases it on unmount', () => {
  const audio = document.createElement('audio');
  vi.mocked(getAudio).mockReturnValue(audio);
  vi.mocked(getMixBeat).mockReturnValue({ phase: 0.5 });
  vi.mocked(getPlayhead).mockReturnValue({ sec: 15, paused: false });
  const motion = Object.assign(new EventTarget(), { matches: false });
  vi.stubGlobal('matchMedia', () => motion);
  vi.stubGlobal('IS_REACT_ACT_ENVIRONMENT', true);
  let nextId = 0;
  const pending = new Set<number>();
  vi.stubGlobal('requestAnimationFrame', () => {
    pending.add(++nextId);
    return nextId;
  });
  vi.stubGlobal('cancelAnimationFrame', (id: number) => pending.delete(id));
  const container = document.createElement('div');
  const root = createRoot(container);
  function Scrubber() {
    return createElement('div', { ref: useScrubber().bar });
  }
  try {
    act(() => root.render(createElement(Scrubber)));
    audio.dispatchEvent(new Event('seeked'));
    audio.dispatchEvent(new Event('seeked'));
    expect(pending.size).toBe(1);
    motion.matches = true;
    motion.dispatchEvent(new Event('change'));
    expect(pending.size).toBe(1);
    expect(container.firstElementChild?.getAttribute('style')).toContain('--progress: 1');
  } finally {
    act(() => root.unmount());
    vi.unstubAllGlobals();
  }
  expect(pending.size).toBe(0);
});
