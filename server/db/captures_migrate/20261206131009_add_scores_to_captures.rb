class AddScoresToCaptures < ActiveRecord::Migration[8.1]
  def change
    add_column :captures, :scores, :json
  end
end
