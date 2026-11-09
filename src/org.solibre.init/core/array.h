/*
 * ARRAY_SIZE: the number of elements of an array, for the static tables the
 * init walks.
 */
#ifndef CORE_ARRAY_H
#define CORE_ARRAY_H

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

#endif /* CORE_ARRAY_H */
