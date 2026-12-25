class CreatePresentationStyles < ActiveRecord::Migration[8.1]
  def change
    create_table :presentation_styles do |t|
      t.text :css, null: false, default: ""

      t.timestamps
    end
  end
end
