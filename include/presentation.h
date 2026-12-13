#ifndef POPSWIDE_PRESENTATION_H
#define POPSWIDE_PRESENTATION_H
/* Sparse read-only evidence. Black content is not a certified border/crop. */
typedef struct {unsigned int left,top,right,bottom,samples,lit;} PwPictureBounds;
int pw_picture_bounds(const void *,int,int,PwPictureBounds *);
#endif
