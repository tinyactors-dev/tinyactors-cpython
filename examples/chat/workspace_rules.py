# The workspace's helpers: plain functions of the values the chart passes
# A module the host gives its charts (main.py, modules=): the workspace chart
# calls workspace_rules.f(...), and each function gets the evaluating session first.
# them, so the chart reads as what happens and this file as how.

def _valid_name(name):
    # A room's name is part of its actor's name, and so of its address:
    # these characters need no percent-encoding there.
    return isinstance(name, str) and 0 < len(name) <= 64 and all(c in "abcdefghijklmnopqrstuvwxyz0123456789-" for c in name)


def may_create(session, owners, rooms, event):
    name = event.data["name"]
    return event.data["user"] in owners and _valid_name(name) and name not in rooms


def refusal(session, owners, event):
    name = event.data["name"]
    if event.data["user"] not in owners:
        return {"name": name, "reason": "not an owner"}
    if not _valid_name(name):
        return {"name": name, "reason": "invalid name"}
    return {"name": name, "reason": "exists"}


def room_actor(session, workspace, name):
    return "room." + workspace + "." + name


def request(session, event):
    return {"name": event.data["name"], "origin": event.origin}


def added(session, items, item):
    return items if item in items else items + [item]


def removed(session, items, item):
    return [i for i in items if i != item]


def with_entry(session, table, key, value):
    return {**table, key: value}


def without_entry(session, table, key):
    return {k: v for k, v in table.items() if k != key}
