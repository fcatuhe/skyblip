module DiagramsHelper
  def failure_diagram(id, panels:, compact: false, marker: false, hold_panel: nil, &block)
    render "shared/failure_grid", id:, panels:, compact:, marker:, hold_panel:, block:
  end

  def diagram_own(cx, cy)
    tag.path(class: "diagram-own", d: "M#{cx},#{cy - 7} L#{cx + 5},#{cy + 6} L#{cx},#{cy + 3} L#{cx - 5},#{cy + 6} z")
  end

  def diagram_diamond(cx, cy, css)
    tag.path(class: css, d: "M#{cx},#{cy - 6} L#{cx + 5},#{cy} L#{cx},#{cy + 6} L#{cx - 5},#{cy} z")
  end

  def diagram_cross(cx, cy)
    tag.circle(class: "diagram-dot--missed", cx:, cy:, r: 7) +
      tag.path(class: "diagram-dot-cross", d: "M#{cx - 4},#{cy - 4} L#{cx + 4},#{cy + 4} M#{cx + 4},#{cy - 4} L#{cx - 4},#{cy + 4}")
  end

  def diagram_mast(cx, foot, tall)
    tag.path(class: "diagram-change", fill: "none", d: "M#{cx - 5},#{foot} L#{cx},#{foot - tall} L#{cx + 5},#{foot} M#{cx - 3},#{foot - tall / 3} H#{cx + 3}") +
      tag.circle(class: "diagram-own", cx:, cy: foot - tall, r: 2.5)
  end

  def diagram_cylinder(cx, cy, half, rise)
    tag.path(class: "diagram-silent", d: "M#{cx - half},#{cy - rise} V#{cy + rise} A#{half},#{half / 3} 0 0 0 #{cx + half},#{cy + rise} V#{cy - rise} A#{half},#{half / 3} 0 0 0 #{cx - half},#{cy - rise} z") +
      tag.path(class: "diagram-lost", d: "M#{cx - half},#{cy - rise} A#{half},#{half / 3} 0 0 0 #{cx + half},#{cy - rise}")
  end
end
