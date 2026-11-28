/*
 * The events the fake owners record for the built-in user's folders (desktop
 * R3): each made for `app` at 0700, in the table's order.
 */
#ifndef FAKES_USER_EVENTS_H
#define FAKES_USER_EVENTS_H

#define USER_HOME "/users/user"
#define ENSURE_FOLDER(path) "ensure-folder " path " uid=102 gid=102 0700\n"
#define USER_FOLDERS                          \
	ENSURE_FOLDER(USER_HOME)              \
	ENSURE_FOLDER(USER_HOME "/desktop")   \
	ENSURE_FOLDER(USER_HOME "/documents") \
	ENSURE_FOLDER(USER_HOME "/downloads") \
	ENSURE_FOLDER(USER_HOME "/music")     \
	ENSURE_FOLDER(USER_HOME "/pictures")  \
	ENSURE_FOLDER(USER_HOME "/videos")

#endif /* FAKES_USER_EVENTS_H */
