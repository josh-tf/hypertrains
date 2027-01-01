// The README / ficsit.app banner, the 1024px logo, the tier line-ups and the two windows (docs/media), from
// scripts/render-looks.py's "clear" renders, trimmed into docs/media/render-<part><tier>.png.
// Run: node scripts/make-banner.mjs   (see brand.mjs for what it needs, and OpenSans Bold, the game's own font, for the windows: FONT)
import {readFileSync} from 'node:fs';
import {banner, draw, lineup, logo, page} from './brand.mjs';
const FONT = process.env.FONT ?? new URL('../../teleportlogistics/assets/vendor/OpenSans/OpenSans-Bold.ttf', import.meta.url).pathname;
const render = n => `docs/media/render-Hyper${n}.png`, ink = '#6B4300';
const TIER = ['Mk1', 'Mk2', 'Mk3', 'Mk4', 'Mk5', 'Mk6', 'Flux'];
const tiers = (part, notes, picture, last = []) => lineup(ink, [...notes.map((note, t) => [render(part + TIER[t]), TIER[t].replace('Mk', 'Mk.'), note]), ...last], {columns: 4, picture});
// The windows as HypertrainsWidget.cpp lays them out (1240 wide). Font sizes there x 1.2 are pixels here.
const line = (size, colour, text, more = '') => `<div style="font:700 ${size * 1.2}px/1.36 Plate;color:${colour};white-space:nowrap;overflow:hidden;text-overflow:ellipsis;${more}">${text}</div>`;
const WHITE = '#e8e8e8', MUTED = '#adadad', ORANGE = '#e8963c', RED = '#ff6a55';
const button = (text, on = false, more = '') => `<div style="background:${on ? '#aa601a' : '#414141'};padding:5px 10px;text-align:center;${more}">${line(14, WHITE, text)}</div>`;
const field = (text, hint = false, more = '') => `<div style="background:#141414;padding:3px 12px;${more}">${line(16, hint ? '#777' : WHITE, text)}</div>`;
const caption = (text, more = '') => line(12, MUTED, text, 'margin-bottom:6px;' + more);
const panel = (body, more = '') => `<div style="background:#333;padding:14px;${more}">${body}</div>`;
const row = (body, more = '') => `<div style="display:flex;align-items:center;gap:6px;margin-bottom:6px;${more}">${body}</div>`;
const wide = body => `<div style="flex:1;min-width:0">${body}</div>`;
const shell = (title, trains, body, save) => `<div style="width:1240px;background:#202021;font-size:0">
  ${row(wide(line(18, WHITE, title, 'padding:0 16px')) + button('Routes', !trains, 'width:150px;height:42px;padding-top:9px') + button('Trains', trains, 'width:150px;height:42px;padding-top:9px') + button('×', false, 'width:54px;height:42px;padding-top:9px'), 'background:#3e3e3e;margin:0')}
  <div style="padding:8px">${body}${panel(row((save ? button('Save', true, 'width:140px') + button('Station menu') : '') + wide(line(12, MUTED, 'E or Esc closes this window', 'padding-left:8px')) + button('Close'), 'margin:0'), 'margin-top:8px;padding:10px 14px')}</div></div>`;
const stop = ([name, keep], i) => row(`${wide(line(14, WHITE, `${i + 1}. ${name}`))}<div style="width:110px">${field(keep || 'No limit', !keep)}</div>${['▲', '▼', '×'].map(each => button(each)).join('')}`);
const ROUTE = shell('Iron Hub', false, `<div style="display:flex;gap:8px;height:620px">
  ${panel(caption('ROUTES') + button('New route', false, 'margin-bottom:8px') + ['Coal to Steel Works', 'Iron and copper', 'Oil coast'].map((name, i) => button(name, i === 1, 'margin-bottom:6px')).join(''), 'width:230px')}
  ${panel(caption('NAME') + field('Iron and copper', false, 'margin-bottom:12px') + caption('STOPS, AND THE ITEMS TO KEEP AT EACH')
    + `<div style="height:176px">${[['Iron Hub'], ['Steel Works', '9600'], ['Motor Plant', '4800'], ['North Outpost', '2400']].map(stop).join('')}</div>`
    + `<div style="display:flex;gap:12px"><div>${caption('NEXT STOP')}${row(button('In turn') + button('Lowest stock', true))}</div></div><div style="margin-top:6px">${caption('LEAVE A LOADING STOP')}${row(button('After loading once') + button('When full') + button('When full, or after a time', true))}</div><div style="display:flex;gap:12px;margin-top:6px">${wide(caption('FULL MEANS (%)') + field('80'))}${wide(caption('LONGEST WAIT (S)') + field('120'))}</div>`
    + `<div style="font:700 14.4px/1.36 Plate;color:${MUTED};margin-top:8px">Leaves once the train is 80% full, or after 120 seconds, whichever comes first.</div>`
    + `<div style="font:700 14.4px/1.36 Plate;color:${MUTED};margin-top:8px">A stop is skipped once its unloading platforms hold the items to keep (m³ for fluids), counting what trains are bringing. Docking rules and filters: in the station menu's timetable.</div>`, 'flex:1.35;min-width:0')}
  ${panel(caption('STATIONS') + field('Search', true, 'margin-bottom:8px') + ['Coal Ridge', 'Desert Refinery', 'Quartz Cave'].map(name => row(wide(line(14, WHITE, name)) + button('Add'))).join('')
    + caption('TRAINS ON THIS ROUTE', 'margin-top:14px') + ['Iron Express', 'Iron Express 2'].map(name => row(wide(line(14, WHITE, name)) + button('Copy') + button('Remove', true))).join('') + row(wide(line(14, WHITE, 'Coal Runner')) + button('Copy') + button('Add')), 'flex:1;min-width:0')}</div>`, true);
const TRAINS = [['Iron Express', 'Under way', 'Steel Works', '100%', 'Iron and copper'], ['Iron Express 2', 'Waiting: every stop has enough', 'Iron Hub', '100%', 'Iron and copper', ORANGE], ['Coal Runner', 'Waiting for a load', 'Coal Ridge', '62%', 'Coal to Steel Works', ORANGE],
  ['Oil Coast Tanker', 'At a station', 'Desert Refinery', '45%', 'Oil coast'], ['Old Reliable', 'No power', 'Quartz Cave', '18%', '', RED], ['Scenic Tour', 'Driven by a player', '', '0%', '']];
const cells = (list, more = '') => row(wide(list[0]) + [290, 250, 80, 220].map((width, i) => `<div style="width:${width}px;padding-right:10px">${list[i + 1]}</div>`).join(''), more);
const OVERVIEW = shell('Train Console', true, panel(cells(['TRAIN', 'STATUS', 'STOP', 'LOAD', 'ROUTE'].map(text => caption(text, 'margin:0')))
  + TRAINS.map(([name, status, at, load, route, colour = WHITE]) => cells([line(14, WHITE, name), line(14, colour, status), line(14, WHITE, at || '&nbsp;'), line(14, WHITE, load), route ? button(route) : line(13, MUTED, 'Its own timetable', 'padding:5px 0')])).join('')));
const LINE = [[render('LocomotiveFlux'), 0, 0, 100], [render('FreightCarMk6'), 92, 0, 92], [render('TrainStationFlux'), 178, 0, 112]];
await draw({
  'banner.png': banner({name: 'Hypertrains', tagline: 'Faster trains and routes that several can share', floor: '#F9D77E', ink, models: LINE, modelsLeft: 800}),
  'logo.png': logo([[render('LocomotiveFlux'), 0, 0, 100]]),
  'lineup-locomotives.png': tiers('Locomotive', [160, 200, 250, 300, 375, 450, 600].map(speed => `${speed} km/h`), 130),
  'lineup-freight-cars.png': tiers('FreightCar', [40, 48, 56, 64, 80, 96, 128].map(slots => `${slots} stacks`), 130),
  'lineup-stations.png': tiers('TrainStation', ['75 MW', '100 MW', '150 MW', '225 MW', '325 MW', '450 MW', '900 MW'], 130, [['docs/media/render-HyperTrainConsole.png', 'Train Console', 'Opens the windows anywhere', {width: 130}]]),
  'lineup-platforms.png': tiers('FreightPlatform', ['60 stacks, 22 s', '72 stacks, 18 s', '84 stacks, 13.5 s', '96 stacks, 11 s', '120 stacks, 9 s', '144 stacks, 8 s', '192 stacks, 7 s'], 130, [[render('FluidPlatformFlux'), 'Fluid platform', 'Every tier too']]),
  'route.png': page(`<div style="zoom:${804 / 1240}">${ROUTE}</div>`),
  'trains.png': page(`<div style="zoom:${804 / 1240}">${OVERVIEW}</div>`),
}, `@font-face{font-family:Plate;src:url(data:font/ttf;base64,${readFileSync(FONT, 'base64')});font-weight:700}`);
