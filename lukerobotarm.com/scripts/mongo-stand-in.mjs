// A database for the checks: `const mongo = await startMongo()`. It answers the greeting and the prices and does as is set:
// `hangs` (greets, then says nothing any more), `waitsMs` before the prices, `mini` the price it knows. It counts: `finds`
// who asked for the prices, `accepted` all connections, `connections()` the open ones. `url` is for LUKE_MONGO_URL.
import net from 'node:net';
import { BSON } from 'mongodb';

let answerId = 10;

function answerTo(packet, doc) {
  const payload = BSON.serialize(doc);
  const isMessage = packet.readInt32LE(12) === 2013;
  const head = Buffer.alloc(isMessage ? 21 : 36);
  head.writeInt32LE(head.length + payload.length, 0);
  head.writeInt32LE(++answerId, 4);
  head.writeInt32LE(packet.readInt32LE(4), 8);
  head.writeInt32LE(isMessage ? 2013 : 1, 12); // OP_MSG or OP_REPLY
  if (!isMessage) {
    head.writeInt32LE(8, 16); // AwaitCapable
    head.writeInt32LE(1, 32);
  }
  return Buffer.concat([head, payload]);
}

function reply(cmd, mongo) {
  if (cmd.hello || cmd.isMaster || cmd.ismaster)
    return { isWritablePrimary: true, maxBsonObjectSize: 16777216, maxMessageSizeBytes: 48000000, maxWriteBatchSize: 100000, minWireVersion: 0, maxWireVersion: 21, ok: 1 };
  if (mongo.hangs) return null;
  if (cmd.find === 'prices') {
    mongo.finds++;
    return { cursor: { id: 0n, ns: 'Luke.prices', firstBatch: [{ _id: 'shop', models: { mini: mongo.mini, standard: 599, pro: 899 },
      addons: { customColor: 60, camera: 40, gamepad: 25, secondGripper: 50, rotate: 90, dof4: 180, kit: 30, reach: 45, column700: 25, column1000: 55, conveyor: 160 } }] }, ok: 1 };
  }
  if (cmd.find === 'control')
    return { cursor: { id: 0n, ns: 'Luke.control', firstBatch: [{ _id: 'joints', joints: [{ id: 'j1', label: 'Base', min: -90, max: 90, value: 0 }] }] }, ok: 1 };
  return { ok: 1 };
}

export async function startMongo() {
  const sockets = new Set();
  const server = net.createServer((sock) => {
    mongo.accepted++;
    sockets.add(sock);
    sock.on('close', () => sockets.delete(sock));
    sock.on('error', () => {});
    let buf = Buffer.alloc(0);
    sock.on('data', (chunk) => {
      buf = Buffer.concat([buf, chunk]);
      while (buf.length >= 16 && buf.length >= buf.readInt32LE(0)) {
        const packet = buf.subarray(0, buf.readInt32LE(0));
        buf = buf.subarray(packet.length);
        const start = packet.readInt32LE(12) === 2013 ? 21 : packet.indexOf(0, 20) + 9;
        const cmd = BSON.deserialize(packet.subarray(start, start + packet.readInt32LE(start)));
        const doc = reply(cmd, mongo);
        if (doc) setTimeout(() => sock.write(answerTo(packet, doc)), cmd.find ? mongo.waitsMs : 0);
      }
    });
  });
  const mongo = {
    hangs: false, waitsMs: 0, mini: 299, finds: 0, accepted: 0,
    connections: () => sockets.size,
    /** The database is gone: open connections end, new ones are refused. */
    stop() {
      server.close();
      for (const sock of sockets) sock.destroy();
    },
  };
  await new Promise((done) => server.listen(0, '127.0.0.1', done));
  mongo.url = `mongodb://127.0.0.1:${server.address().port}/Luke`;
  return mongo;
}
