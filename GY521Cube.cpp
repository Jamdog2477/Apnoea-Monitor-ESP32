#include "GY521Cube.h"
#include <math.h>

namespace {
struct Point3 { float x,y,z; };
struct Point2 { int x,y; float depth; };
struct Face { uint8_t a,b,c,d; const char* label; uint16_t color; };
const Point3 corners[8] = {
  {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},
  {-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}
};
const Face faces[6] = {
  {4,5,6,7,GY521CubeConfig::FRONT_TEXT, GY521CubeConfig::FRONT_COLOR},
  {1,0,3,2,GY521CubeConfig::BACK_TEXT, GY521CubeConfig::BACK_COLOR},
  {3,7,6,2,GY521CubeConfig::TOP_TEXT, GY521CubeConfig::TOP_COLOR},
  {0,1,5,4,GY521CubeConfig::BOTTOM_TEXT, GY521CubeConfig::BOTTOM_COLOR},
  {0,4,7,3,GY521CubeConfig::LEFT_TEXT, GY521CubeConfig::LEFT_COLOR},
  {5,1,2,6,GY521CubeConfig::RIGHT_TEXT, GY521CubeConfig::RIGHT_COLOR}
};
}

void GY521Cube::draw(TFT_eSPI& tft, int centerX, int centerY, int halfSize,
                     float pitchDegrees, float rollDegrees) {
  if (!isfinite(pitchDegrees) || !isfinite(rollDegrees) || halfSize < 4) return;
  const float pitch=pitchDegrees*PI/180.0f, roll=rollDegrees*PI/180.0f;
  const float cp=cosf(pitch),sp=sinf(pitch),cr=cosf(roll),sr=sinf(roll);
  Point2 p[8];
  // Camera is located along +Z, with a slight fixed view tilt so the cube
  // displays three faces in the neutral orientation.
  for (int i=0;i<8;++i) {
    float x=corners[i].x,y=corners[i].y,z=corners[i].z;
    float yr=y*cr-z*sr,zr=y*sr+z*cr;
    float xr=x*cp+zr*sp,zz=-x*sp+zr*cp;
    float xview=xr*0.8660254f+zz*0.5f;
    float zview=-xr*0.5f+zz*0.8660254f;
    float yview=yr*0.9396926f-zview*0.3420201f;
    float depth=yr*0.3420201f+zview*0.9396926f;
    p[i]={centerX+(int)lroundf(halfSize*xview),
          centerY+(int)lroundf(halfSize*yview),depth};
  }
  struct VisibleFace { uint8_t id; float depth; } visible[6];
  int count=0;
  for(int i=0;i<6;++i){
    const Face& f=faces[i];
    float ax=(float)(p[f.b].x-p[f.a].x), ay=(float)(p[f.b].y-p[f.a].y);
    float bx=(float)(p[f.c].x-p[f.a].x), by=(float)(p[f.c].y-p[f.a].y);
    // Face winding is consistent with screen Y increasing downward.
    // Draw only the camera-facing polygons.
    if(ax*by-ay*bx <= 0) continue;
    visible[count++]={(uint8_t)i,(p[f.a].depth+p[f.b].depth+p[f.c].depth+p[f.d].depth)*0.25f};
  }
  for(int i=0;i<count;++i)for(int j=i+1;j<count;++j)
    if(visible[j].depth<visible[i].depth){auto tmp=visible[i];visible[i]=visible[j];visible[j]=tmp;}
  for(int k=0;k<count;++k){
    const Face& f=faces[visible[k].id];
    tft.fillTriangle(p[f.a].x,p[f.a].y,p[f.b].x,p[f.b].y,p[f.c].x,p[f.c].y,f.color);
    tft.fillTriangle(p[f.a].x,p[f.a].y,p[f.c].x,p[f.c].y,p[f.d].x,p[f.d].y,f.color);
    const uint8_t ids[5]={f.a,f.b,f.c,f.d,f.a};
    for(int j=0;j<4;++j)tft.drawLine(p[ids[j]].x,p[ids[j]].y,p[ids[j+1]].x,p[ids[j+1]].y,GY521CubeConfig::EDGE_COLOR);
    const int tx=(p[f.a].x+p[f.b].x+p[f.c].x+p[f.d].x)/4;
    const int ty=(p[f.a].y+p[f.b].y+p[f.c].y+p[f.d].y)/4;
    // Do not draw text if the projected face is too narrow to fit it.
    int minX=p[f.a].x,maxX=p[f.a].x;
    for(int j=1;j<4;++j){int x=p[ids[j]].x;if(x<minX)minX=x;if(x>maxX)maxX=x;}
    if(maxX-minX >= tft.textWidth(f.label,GY521CubeConfig::LABEL_FONT)+4){
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(GY521CubeConfig::LABEL_COLOR,f.color);
      tft.drawString(f.label,tx,ty,GY521CubeConfig::LABEL_FONT);
    }
  }
  tft.setTextDatum(TL_DATUM);
}
