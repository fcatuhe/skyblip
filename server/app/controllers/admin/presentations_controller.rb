class Admin::PresentationsController < Admin::ApplicationController
  before_action :set_presentation, only: %i[show edit update destroy]

  def index
    @presentations = Presentation.order(updated_at: :desc)
  end

  def show
  end

  def new
    @presentation = Presentation.new
  end

  def create
    @presentation = Presentation.new(presentation_params)

    if @presentation.save
      redirect_to admin_presentation_path(@presentation), notice: "Presentation created."
    else
      render :new, status: :unprocessable_content
    end
  end

  def edit
  end

  def update
    if @presentation.update(presentation_params)
      redirect_to admin_presentation_path(@presentation), notice: "Presentation updated."
    else
      render :edit, status: :unprocessable_content
    end
  end

  def destroy
    @presentation.destroy
    redirect_to admin_presentations_path, notice: "Presentation deleted.", status: :see_other
  end

  private
    def set_presentation
      @presentation = Presentation.find(params[:id])
    end

    def presentation_params
      params.expect(presentation: %i[title body css])
    end
end
