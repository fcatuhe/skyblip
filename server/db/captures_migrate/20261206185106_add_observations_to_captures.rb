class AddObservationsToCaptures < ActiveRecord::Migration[8.1]
  def change
    add_column :captures, :observations, :json
  end
end
