class IndexAhoyEventsOnVisitIdAndName < ActiveRecord::Migration[8.1]
  def change
    add_index :ahoy_events, [ :visit_id, :name ]
    remove_index :ahoy_events, :visit_id
  end
end
