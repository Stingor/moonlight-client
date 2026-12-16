#include "ro/render/sky_cover_map.h"

namespace ro::render {

glm::mat4 SkyCoverProjection(const SkyCoverFrame& frame) {
  glm::mat4 from_above(0.0F);
  from_above[0][0] = 1.0F / kSkyCoverHalfSide;
  from_above[1][2] = -2.0F / frame.height_span;
  from_above[2][1] = 1.0F / kSkyCoverHalfSide;
  from_above[3] =
      glm::vec4(-frame.center.x / kSkyCoverHalfSide, -frame.center.y / kSkyCoverHalfSide,
                1.0F + 2.0F * frame.lowest / frame.height_span, 1.0F);
  return from_above;
}

}  // namespace ro::render
