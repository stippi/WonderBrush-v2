//
// SVG path renderer.
//
//----------------------------------------------------------------------------
#define NANOSVG_IMPLEMENTATION

#include <stdio.h>

#include <Bitmap.h>

#include "bitmap_support.h"

#include "Canvas.h"
#include "History.h"
#include "Layer.h"
#include "ShapeStroke.h"
#include "VectorPath.h"

#include "DocumentBuilder.h"

#include <agg_math_stroke.h>
#include <agg_trans_affine.h>


// constructor
DocumentBuilder::DocumentBuilder(NSVGimage* source)
	: fWidth(0),
	  fHeight(0),
	  fViewBox(0.0, 0.0, -1.0, -1.0),
	  fTitle(""),
	  fSource(source)
{
}


// SetTitle
void
DocumentBuilder::SetTitle(const char* title)
{
	fTitle = title;
}

// SetDimensions
void
DocumentBuilder::SetDimensions(uint32 width, uint32 height, BRect viewBox)
{
	fWidth = width;
	fHeight = height;
	fViewBox = viewBox;
}


// convert_cap_mode
static uint32
convert_cap_mode(int nanoSvgMode)
{
       uint32 mode = CAP_MODE_BUTT;
       switch (nanoSvgMode) {
               case NSVG_CAP_BUTT:
                       mode = CAP_MODE_BUTT;
                       break;
               case NSVG_CAP_SQUARE:
                       mode = CAP_MODE_SQUARE;
                       break;
               case NSVG_CAP_ROUND:
                       mode = CAP_MODE_ROUND;
                       break;
       }
       return mode;
}


// convert_cap_mode
static uint32
convert_join_mode(int nanoSvgMode)
{
       uint32 mode = JOIN_MODE_MITER;
       switch (nanoSvgMode) {
               case NSVG_JOIN_MITER:
                       mode = JOIN_MODE_MITER;
                       break;
               case NSVG_JOIN_ROUND:
                       mode = JOIN_MODE_ROUND;
                       break;
               case NSVG_JOIN_BEVEL:
                       mode = JOIN_MODE_BEVEL;
                       break;
               default:
                       break;
       }
       return mode;
}


// GetCanvas
Canvas*
DocumentBuilder::GetCanvas(const char* fallbackName)
{
	double xMin = 0;
	double yMin = 0;
	double xMax = ceil(fSource->width);
	double yMax = ceil(fSource->height);

	BRect bounds;
	if (fViewBox.IsValid())
		bounds = fViewBox;
	else
		bounds.Set(0.0, 0.0, (int32)fWidth - 1, (int32)fHeight - 1);

	BRect boundingBox(xMin, yMin, xMax, yMax);

	if (!bounds.IsValid() || !boundingBox.Intersects(bounds)) {
		bounds = boundingBox;
	}

	BPoint offset(-bounds.left, -bounds.top);
	bounds.OffsetTo(B_ORIGIN);

	Canvas* canvas = new Canvas(bounds);
	if (fTitle.CountChars() > 0) {
		canvas->SetName(fTitle.String());
	} else {
		canvas->SetName(fallbackName);
	}

	Layer* layer = new Layer(bounds);
	canvas->AddLayer(layer);
	History* history = layer->GetHistory();

	for (NSVGshape* shape = fSource->shapes; shape != NULL; shape = shape->next) {
		if (shape->fill.type != NSVG_PAINT_NONE)
			_AddShape(shape, false, offset, layer, history);
		if (shape->stroke.type != NSVG_PAINT_NONE)
			_AddShape(shape, true, offset, layer, history);
	}
	if (layer->InitCheck() >= B_OK) {
		// now we need to render the layer
		BRect mergeRect = bounds;
		BBitmap alphaMap(bounds, 0, B_GRAY8);

		if (alphaMap.InitCheck() >= B_OK) {
			for (int32 i = 0; Stroke* stroke = history->ModifierAt(i); i++) {
				if (stroke->Bounds().Intersects(bounds)) {
					clear_area(&alphaMap, mergeRect);
					mergeRect = bounds & stroke->Bounds();

					mergeRect.left = floorf(mergeRect.left);
					mergeRect.top = floorf(mergeRect.top);
					mergeRect.right = ceilf(mergeRect.right);
					mergeRect.bottom = ceilf(mergeRect.bottom);

					stroke->Draw(&alphaMap, mergeRect);
					stroke->MergeWithBitmap(layer->Bitmap(), &alphaMap, mergeRect, 0);
				}
			}
		}
	}

	return canvas;
}

// _AddShape
void
DocumentBuilder::_AddShape(NSVGshape* svgShape, bool outline,
						   const BPoint& offset, Layer* layer, History* history)
{
	rgb_color color;
	ShapeStroke* object = new ShapeStroke(color);

	for (NSVGpath* svgPath = svgShape->paths; svgPath != NULL;
			svgPath = svgPath->next) {
		VectorPath* path = new (std::nothrow) VectorPath();
		if (!path) {
			delete path;
			return;
		}

		path->SetClosed(svgPath->closed);
		int pointCount = svgPath->npts;
		float* points = svgPath->pts;
		// First entry in the points list is always a "move" to the path
		// starting point
		if (!path->AddPoint(BPoint(points[0], points[1])))
			return;
		path->SetInOutConnected(path->CountPoints() - 1, false);
		pointCount--;
		points += 2;
		while (pointCount > 0) {
			BPoint vector1(points[0], points[1]);
			BPoint vector2(points[2], points[3]);
			BPoint endPoint(points[4], points[5]);
			if (!path->AddPoint(endPoint))
				return;
			int32 start = path->CountPoints() - 2;
			int32 end = path->CountPoints() - 1;
			path->SetInOutConnected(end, false);
			path->SetPointOut(start, vector1);
			path->SetPointIn(end, vector2);
			pointCount -= 3;
			points += 6;
		}
		// FIXME handle closed vs open paths

		object->AddPath(path);
	}

	// object->SetName(svgShape->id);
	object->TranslateBy(offset);

	NSVGpaint* paint = NULL;

	if (outline) {
		paint = &svgShape->stroke;

		object->SetAlpha((uint8)(svgShape->opacity * 255));
		object->SetOutline(true);
		object->SetOutlineWidth(svgShape->strokeWidth);
		object->SetCapMode(convert_cap_mode(svgShape->strokeLineCap));
		object->SetJoinMode(convert_join_mode(svgShape->strokeLineJoin));
	} else {
		paint = &svgShape->fill;
		object->SetAlpha((uint8)(svgShape->opacity * 255));
		if (svgShape->fillRule == NSVG_FILLRULE_EVENODD)
			object->SetFillingRule(FILL_MODE_EVEN_ODD);
		else
			object->SetFillingRule(FILL_MODE_NON_ZERO);
	}

	object->UpdateBounds();

	Gradient gradient(true);
	switch(paint->type) {
		case NSVG_PAINT_COLOR:
			color.red = paint->color & 0xFF;
			color.green = (paint->color >> 8) & 0xFF;
			color.blue = (paint->color >> 16) & 0xFF;
			color.alpha = (paint->color >> 24) & 0xFF;
			break;
		case NSVG_PAINT_LINEAR_GRADIENT:
		{
			gradient.SetType(GRADIENT_LINEAR);
			// The base gradient axis in Icon-O-Matic is a horizontal line from
			// (-64, 0) to (64, 0). The base gradient axis used by nanosvg is
			// a vertical line from (0, 0) to (0, 1). This initial transform
			// converts from one space to the other.
			agg::trans_affine baseTransform(0, 1.0/128.0, -1.0/128.0, 0,
					-0.5, 0.5);
			gradient.multiply(baseTransform);
			break;
		}
		case NSVG_PAINT_RADIAL_GRADIENT:
		{
			gradient.SetType(GRADIENT_CIRCULAR);
			agg::trans_affine baseTransform(0, 1.0/64.0, -1.0/64.0, 0,
					0, 0);
			gradient.multiply(baseTransform);
			break;
		}
	}

	if (paint->type != NSVG_PAINT_COLOR) {
		gradient.SetInterpolation(INTERPOLATION_LINEAR);
		agg::trans_affine gradientTransform(
				paint->gradient->xform[0], paint->gradient->xform[1],
				paint->gradient->xform[2], paint->gradient->xform[3],
				paint->gradient->xform[4], paint->gradient->xform[5]
				);

		// The transform from nanosvg converts a screen space coordinate into
		// a gradient offset. It is the inverse of what we need at this stage,
		// so we just invert it and multiply our base transform with it.
		gradient.multiply_inv(gradientTransform);

		for (int i = 0; i < paint->gradient->nstops; i++) {
			rgb_color stopColor;
			stopColor.red = paint->gradient->stops[i].color & 0xFF;
			stopColor.green = (paint->gradient->stops[i].color >> 8) & 0xFF;
			stopColor.blue = (paint->gradient->stops[i].color >> 16) & 0xFF;
			stopColor.alpha = (paint->gradient->stops[i].color >> 24) & 0xFF;
			gradient.AddColor(stopColor, paint->gradient->stops[i].offset);
		}

		color_step* step = gradient.ColorAt(0);
		if (step) {
			color.red               = step->color.red;
			color.green             = step->color.green;
			color.blue              = step->color.blue;
			color.alpha             = step->color.alpha;
		}

		object->SetGradient(&gradient);
		object->SetMode(MODE_GRADIENT);
		object->SetRenderer(object->DefaultRenderer());
	} else {
		object->SetColor(color);
	}

	layer->Touch(object->Bounds());

	history->AddModifier(object);
}

