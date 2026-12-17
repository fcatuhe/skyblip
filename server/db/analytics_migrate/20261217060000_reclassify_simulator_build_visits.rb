class ReclassifySimulatorBuildVisits < ActiveRecord::Migration[8.1]
  def up
    Analytics::Visit.section_briefing.joins(:ahoy_visit).includes(ahoy_visit: :events).find_each do |visit|
      section = Analytics::Visit::Section.new(visit.ahoy_visit.events).name.to_s
      visit.update_column(:entry_section, section) if section != visit.entry_section
    end
  end

  def down
  end
end
