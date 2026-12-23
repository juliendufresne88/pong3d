import { handle } from "./handler.js";
import { createD1Store } from "./store.js";

export default {
  async fetch(request, env) {
    return handle(request, {
      store: createD1Store(env.DB),
      key: env.PONG_BUILD_KEY || "",
      now: () => Date.now(),
    });
  },
};
