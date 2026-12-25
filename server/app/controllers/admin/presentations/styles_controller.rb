class Admin::Presentations::StylesController < Admin::ApplicationController
  before_action :set_style

  def edit
  end

  def update
    if @style.update(style_params)
      redirect_to admin_presentations_path, notice: "Shared CSS updated."
    else
      render :edit, status: :unprocessable_content
    end
  end

  private
    def set_style
      @style = Presentation::Style.current
    end

    def style_params
      params.expect(presentation_style: %i[css])
    end
end
