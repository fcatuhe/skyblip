class AddPanelToUnits < ActiveRecord::Migration[8.1]
  def change
    add_column :units, :panel, :string
    add_column :units, :panel_vcoms, :json, null: false, default: []
    add_index :units, :panel
  end
end
