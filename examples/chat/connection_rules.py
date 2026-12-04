# The connection's helpers.
# A module the host gives its charts (main.py, modules=): the connection chart
# calls connection_rules.f(...), and each function gets the evaluating session first.
# Actor names use only characters that need no percent-encoding in an
# address (letters, digits, "-", ".", "_", "~"), so the address is the name
# as written.

def room_address(session, workspace, room):
    return "tinyactors://chat/@room." + workspace + "." + room


def workspace_address(session, workspace):
    return "tinyactors://chat/@workspace." + workspace


def added(session, items, item):
    return items if item in items else items + [item]


def removed(session, items, item):
    return [i for i in items if i != item]


def frame(session, event, data):
    return {"event": event, "data": data}
