# The workspace's logic: a module the host gives its charts (main.py,
# modules={"workspace": workspace}). A chart calls workspace.refusal(name);
# each function gets the evaluating session first, and reads the chart's
# variables through it or takes them as arguments.


def refusal(session, name):
    """Why a new room is refused, or None."""
    rooms, creating = session.rooms, session.creating
    if not isinstance(name, str) or len(name) == 0 or len(name) > 32 or not all(c in "abcdefghijklmnopqrstuvwxyz0123456789-" for c in name):
        return "invalid name"
    if name in rooms or any(pending["name"] == name for pending in creating.values()):
        return "exists"
    return None


def without(session, table, key):
    return {k: v for k, v in table.items() if k != key}


def online(session, roster, but):
    """The users who are online, but `but`."""
    return [user for user, status in roster.items() if status != "offline" and user != but]


def came_online(session, roster, event):
    return roster.get(event.data["user"], "offline") == "offline" and event.data["status"] != "offline"
