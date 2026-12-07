class AddRefreshTimesToCaptures < ActiveRecord::Migration[8.1]
  def change
    add_column :captures, :refresh_times, :json
  end
end
