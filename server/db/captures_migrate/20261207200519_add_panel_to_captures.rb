class AddPanelToCaptures < ActiveRecord::Migration[8.1]
  def change
    add_column :captures, :panel, :string
    add_index :captures, :panel
  end
end
