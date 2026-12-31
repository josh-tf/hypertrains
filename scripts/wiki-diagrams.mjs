// The two diagrams on the wiki (docs/wiki/images). Run: node scripts/wiki-diagrams.mjs   (see brand.mjs for what it needs)
import {draw, page} from './brand.mjs';
const ink = '#6B4300', track = '#8a8f94', go = '#AA601A', soft = '#E9EDEF', floor = '#F9D77E';
const words = (x, y, text, size = 16, weight = 650, more = '') => `<text x="${x}" y="${y}" font-size="${size}" font-weight="${weight}" fill="${ink}" text-anchor="middle" ${more}>${text}</text>`;
const svg = (height, body) => page(`<svg width="804" height="${height}" viewBox="0 0 804 ${height}" style="font-family:Brand;overflow:visible"><defs><marker id="a" viewBox="0 0 10 10" refX="7" refY="5" markerWidth="4.5" markerHeight="4.5" orient="auto"><path d="M0 0L10 5L0 10z" fill="${go}"/></marker></defs>${body}</svg>`);
const line = (d, colour = track, more = '') => `<path d="${d}" fill="none" stroke="${colour}" stroke-width="6" stroke-linecap="round" ${more}/>`;

// Lowest stock: the numbers are the example on the Routes page.
const stop = (y, name, stock, keep, note, on) => {
  const share = stock / keep;
  return `<rect x="440" y="${y}" width="364" height="92" rx="10" fill="${on ? floor : soft}"/>
  ${words(460, y + 32, name, 24, 850, 'style="text-anchor:start"')}${words(784, y + 32, note, 19, 650, 'style="text-anchor:end"')}
  <rect x="460" y="${y + 46}" width="324" height="12" rx="6" fill="#fff"/><rect x="460" y="${y + 46}" width="${324 * share}" height="12" rx="6" fill="${go}"/>
  ${words(460, y + 80, `${stock.toLocaleString('en')} of ${keep.toLocaleString('en')} to keep: ${Math.round(share * 100)}%`, 17, 650, 'style="text-anchor:start"')}`;
};
const lowest = svg(312, `${line('M200 156H300V46H424', go, 'marker-end="url(#a)"')}${line('M300 156H424', track, 'stroke-dasharray="1 14"')}${line('M300 156V266H424', track, 'stroke-dasharray="1 14"')}
  <rect x="0" y="100" width="200" height="112" rx="10" fill="${soft}"/>${words(100, 140, 'Iron Hub', 24, 850)}${words(100, 166, 'A loaded train', 17)}${words(100, 188, 'is ready to leave', 17)}
  ${stop(0, 'Motor Plant', 2400, 9600, 'Goes here', true)}${stop(110, 'Frame Factory', 3600, 4800, 'Next in need')}${stop(220, 'North Outpost', 2400, 2400, 'Skipped')}`);

// The Railcar's line: each station's arrow is the way a train goes through it.
const station = (x, name, way) => `<rect x="${x}" y="52" width="180" height="56" rx="8" fill="${floor}"/>${words(x + 90, 40, name, 24, 850)}${line(way > 0 ? `M${x + 50} 80H${x + 128}` : `M${x + 130} 80H${x + 52}`, go, 'marker-end="url(#a)"')}`;
const end = x => `<path d="M${x} 60V100" stroke="${ink}" stroke-width="8" stroke-linecap="round"/>`;
const shuttle = svg(178, `${line('M12 80H792')}${end(12)}${end(792)}${station(40, 'Station A', -1)}${station(584, 'Station B', 1)}
  ${words(130, 134, 'Faces its dead end', 18)}${words(674, 134, 'Faces its dead end', 18)}${words(402, 60, 'One track, no loops', 18)}
  ${words(402, 168, 'The Railcar stops at a station, turns round where it stands and drives back to the other', 18)}`);
await draw({'../wiki/images/lowest-stock.png': lowest, '../wiki/images/railcar-line.png': shuttle});
