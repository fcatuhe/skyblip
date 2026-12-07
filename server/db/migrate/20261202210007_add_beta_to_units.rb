class AddBetaToUnits < ActiveRecord::Migration[8.1]
  def change
    add_column :units, :beta, :boolean, default: false, null: false
  end
end
