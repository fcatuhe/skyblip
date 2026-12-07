class RemoveBetaFromUnits < ActiveRecord::Migration[8.1]
  def change
    remove_column :units, :beta, :boolean, default: false, null: false
  end
end
