# tinyactors-cpython 0.5.2

### Summary

An ask can now continue a trace. `await actor.ask(event, data=None, *, traceparent=None)` takes a W3C `traceparent`, as `send` does: the asked actor's step joins that trace, and text that does not parse starts a new one (`ef13044`). A server that answers HTTP requests by asking actors can pass each request's header on, so a trace runs from the client through the actors that answered it; an ask without it starts its own trace, as before. This matches `@tinyactors/node`'s option of the same name.

The release repository's snapshot now keeps its Markdown links working outside the monorepo and its README names the monorepo directory, tag and commit it mirrors (`3676fd2`).

### Changes

**Added**

- an ask continues a trace (ef13044)
- release repositories stand alone, with a mirror notice (3676fd2)
