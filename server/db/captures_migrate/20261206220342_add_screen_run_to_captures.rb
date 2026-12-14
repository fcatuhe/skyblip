class AddScreenRunToCaptures < ActiveRecord::Migration[8.1]
  def change
    add_column :captures, :screen_outcome, :string
    add_column :captures, :screen_reached, :string
  end
end
