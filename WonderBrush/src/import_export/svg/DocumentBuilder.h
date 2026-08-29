//----------------------------------------------------------------------------
//
// SVG path renderer.
//
//----------------------------------------------------------------------------
#ifndef AGG_SVG_PATH_RENDERER_INCLUDED
#define AGG_SVG_PATH_RENDERER_INCLUDED

#include <stdio.h>

#include "Gradient.h"
#include "nanosvg.h"

class Canvas;
class History;
class Layer;

class DocumentBuilder
{
public:
								DocumentBuilder(NSVGimage* image);

			void				SetTitle(const char* title);
			void				SetDimensions(uint32 width, uint32 height, BRect viewBox);

			Canvas*				GetCanvas(const char* fallbackName);

private:
			void				_AddShape(NSVGshape* svgShape, bool outline,
										  const BPoint& offset,
										  Layer* layer, History* history);

			uint32				fWidth;
			uint32				fHeight;
			BRect				fViewBox;
			BString				fTitle;

			NSVGimage*			fSource;
};

#endif
