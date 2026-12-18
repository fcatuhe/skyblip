import test from 'node:test';
import assert from 'node:assert/strict';
import { registerHooks } from 'node:module';

registerHooks({
  resolve(specifier, context, nextResolve) {
    if (specifier.startsWith('controllers/briefing/')) {
      const name = specifier.slice('controllers/briefing/'.length);
      return nextResolve(new URL(`../../app/javascript/controllers/briefing/${name}.js`, import.meta.url).href, context);
    }
    return nextResolve(specifier, context);
  },
});

const {
  answeredAll,
  furthest,
  missingQuestions,
  nextAction,
  playlistFor,
  sayAction,
  screenRunOf,
  wayOnGlass,
  waysShown,
} = await import('../../app/javascript/controllers/briefing/screen_test.js');

const fullAnswers = (ways, reference = false) => ({
  scores: Object.fromEntries(ways.map(way => [way, 'black'])),
  observations: Object.fromEntries(
    ways.map(way => [
      way,
      { first: 'black', trend: 'same', numbers: 'same', white: 'clean', ...(reference ? { reference: 'same' } : {}) },
    ]),
  ),
});

test('playlistFor returns the right playlist for 5, 6 and 7 drives', () => {
  assert.deepEqual(playlistFor(5), ['stock', 'held', 'split', 'vcom', 'lilygo']);
  assert.deepEqual(playlistFor(6), ['stock', 'held', 'split', 'lilygo', 'lilygo_fast', 'rested']);
  assert.deepEqual(playlistFor(7), ['stock', 'held', 'split', 'vcom', 'lilygo', 'reink', 'reink5']);
  assert.deepEqual(playlistFor(null), ['stock', 'held', 'split', 'vcom', 'lilygo']);
});

test('wayOnGlass formats glass labels per playlist including LILYGO F and RESTED', () => {
  assert.equal(wayOnGlass('stock', 6), '1/6 STOCK');
  assert.equal(wayOnGlass('lilygo', 6), '4/6 LILYGO');
  assert.equal(wayOnGlass('lilygo_fast', 6), '5/6 LILYGO F');
  assert.equal(wayOnGlass('rested', 6), '6/6 RESTED');
  assert.equal(wayOnGlass('vcom', 6), 'VCOM');

  assert.equal(wayOnGlass('lilygo', 5), '5/5 LILYGO');
  assert.equal(wayOnGlass('vcom', 7), '4/7 VCOM');
  assert.equal(wayOnGlass('reink', 7), '6/7 REINK');
  assert.equal(wayOnGlass('reink5', 7), '7/7 REINK5');
});

test('furthest and waysShown follow the active playlist', () => {
  assert.equal(furthest(null, 'stock', 6), 'stock');
  assert.equal(furthest('split', 'lilygo_fast', 6), 'lilygo_fast');
  assert.equal(furthest('rested', 'stock', 6), 'rested');

  assert.deepEqual(waysShown('lilygo', false, 'lilygo', 6), ['stock', 'held', 'split', 'lilygo']);
  assert.deepEqual(waysShown('lilygo', false, 'lilygo', 5), ['stock', 'held', 'split', 'vcom', 'lilygo']);
  assert.deepEqual(waysShown(null, true, 'rested', 6), ['stock', 'held', 'split', 'lilygo', 'lilygo_fast', 'rested']);
  assert.deepEqual(waysShown('electrical', false, null, 6), []);
});

test('missingQuestions lists every unanswered required question in order', () => {
  const answers = {
    scores: { stock: 'black' },
    observations: { stock: { first: 'black', trend: 'same', numbers: 'same' } },
  };
  assert.deepEqual(missingQuestions(answers, ['stock'], false), [{ way: 'stock', question: 'white' }]);
  assert.deepEqual(missingQuestions(answers, ['stock'], true), [
    { way: 'stock', question: 'white' },
    { way: 'stock', question: 'reference' },
  ]);
  assert.equal(answeredAll(fullAnswers(['stock', 'held'], true), ['stock', 'held'], true), true);
  assert.equal(answeredAll(fullAnswers(['stock', 'held'], false), ['stock', 'held'], true), false);
});

test('nextAction reports remaining missing count when ended and advances through the 6-drive playlist', () => {
  const six = playlistFor(6);
  const doneAnswers = fullAnswers(six, true);
  assert.deepEqual(
    nextAction({ ended: false, step: 'lilygo', reached: 'lilygo', answers: fullAnswers(['lilygo'], true), reference: true, drives: 6 }),
    { key: 'press', way: 'lilygo', following: 'lilygo_fast', drives: 6 },
  );
  assert.deepEqual(
    nextAction({ ended: false, step: 'rested', reached: 'rested', answers: fullAnswers(['rested'], true), reference: true, drives: 6 }),
    { key: 'press_end', way: 'rested', drives: 6 },
  );

  const partial = fullAnswers(six, false);
  delete partial.observations.stock.white;
  assert.deepEqual(
    nextAction({ ended: true, sent: false, reached: 'rested', answers: partial, reference: false, drives: 6 }),
    { key: 'answer', drives: 6, missing: 1 },
  );
  assert.deepEqual(
    nextAction({ ended: true, sent: false, reached: 'rested', answers: doneAnswers, reference: true, drives: 6 }),
    { key: 'send', drives: 6, missing: 0 },
  );
  assert.deepEqual(
    nextAction({ ended: true, sent: false, reached: 'split', answers: partial, reference: false, drives: 6 }),
    { key: 'stopped_answer', way: 'split', drives: 6, missing: 1 },
  );
});

test('screenRunOf identifies 5, 6 and 7 drive runs including early stops', () => {
  assert.deepEqual(
    screenRunOf([
      { type: 'panel_variant', variant: 'stock' },
      { type: 'panel_variant', variant: 'lilygo_fast' },
      { type: 'screen_test', outcome: 'finished', step: 'rested', variants: 6 },
    ]),
    { reached: 'rested', drives: 6 },
  );
  assert.deepEqual(
    screenRunOf([
      { type: 'panel_variant', variant: 'stock' },
      { type: 'panel_variant', variant: 'held' },
      { type: 'panel_variant', variant: 'split' },
      { type: 'screen_test', outcome: 'alarm', step: 'lilygo', variants: 3 },
    ]),
    { reached: 'lilygo', drives: 6 },
  );
  assert.deepEqual(
    screenRunOf([
      { type: 'panel_variant', variant: 'held' },
      { type: 'screen_test', outcome: 'finished', step: 'lilygo', variants: 5 },
    ]),
    { reached: 'lilygo', drives: 5 },
  );
  assert.deepEqual(
    screenRunOf([
      { type: 'panel_variant', variant: 'stock' },
      { type: 'panel_variant', variant: 'held' },
      { type: 'panel_variant', variant: 'split' },
      { type: 'panel_variant', variant: 'vcom' },
      { type: 'panel_variant', variant: 'lilygo' },
      { type: 'screen_test', outcome: 'finished', step: 'lilygo', variants: 5 },
    ]),
    { reached: 'lilygo', drives: 5 },
  );
  assert.deepEqual(
    screenRunOf([
      { type: 'panel_variant', variant: 'vcom' },
      { type: 'screen_test', outcome: 'alarm', step: 'lilygo', variants: 4 },
    ]),
    { reached: 'lilygo', drives: 7 },
  );
  assert.deepEqual(
    screenRunOf([
      { type: 'panel_variant', variant: 'held' },
      { type: 'screen_test', outcome: 'finished', step: 'reink5', variants: 7 },
    ]),
    { reached: 'reink5', drives: 7 },
  );
  assert.deepEqual(
    screenRunOf([{ type: 'screen_test', outcome: 'stopped', step: 'electrical', variants: 0 }]),
    { reached: null, drives: 6 },
  );
});

test('sayAction formats singular and plural remaining counts', () => {
  globalThis.document = {
    body: {
      dataset: {
        briefingWords: JSON.stringify({
          screen_test: {
            next: {
              answer: {
                one: 'The screen test is done. 1 question left to answer, then send it.',
                other: 'The screen test is done. %{count} questions left to answer, then send it.',
              },
              stopped_answer: {
                one: 'The screen test stopped at %{way}. 1 question left to answer, then send it.',
                other: 'The screen test stopped at %{way}. %{count} questions left to answer, then send it.',
              },
            },
          },
        }),
      },
    },
  };
  assert.equal(
    sayAction({ key: 'answer', drives: 6, missing: 1 }),
    'The screen test is done. 1 question left to answer, then send it.',
  );
  assert.equal(
    sayAction({ key: 'answer', drives: 6, missing: 4 }),
    'The screen test is done. 4 questions left to answer, then send it.',
  );
  assert.equal(
    sayAction({ key: 'stopped_answer', way: 'split', drives: 6, missing: 1 }),
    'The screen test stopped at 3/6 SPLIT. 1 question left to answer, then send it.',
  );
  assert.equal(
    sayAction({ key: 'stopped_answer', way: 'lilygo_fast', drives: 6, missing: 3 }),
    'The screen test stopped at 5/6 LILYGO F. 3 questions left to answer, then send it.',
  );
});
