class CreatePresentations < ActiveRecord::Migration[8.1]
  def change
    create_table :presentations do |t|
      t.string :title, null: false
      t.string :token, null: false
      t.text :body, null: false, default: ""
      t.text :css, null: false, default: ""

      t.timestamps
    end

    add_index :presentations, :token, unique: true
  end
end
